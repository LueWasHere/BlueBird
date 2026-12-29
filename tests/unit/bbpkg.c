#define _POSIX_C_SOURCE 200809L
#include "bbpkg/project.h"
#include "bbpkg/sha256.h"
#include "bbpkg/zip.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void test_sha256_and_crc32(void) {
    char hex[65];

    bb_sha256_bytes_hex("", 0, hex);
    assert(strcmp(hex, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855") == 0);

    bb_sha256_bytes_hex("abc", 3, hex);
    assert(strcmp(hex, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad") == 0);

    const char *two_blocks = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
    bb_sha256_bytes_hex(two_blocks, strlen(two_blocks), hex);
    assert(strcmp(hex, "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1") == 0);

    BbSha256 ctx;
    bb_sha256_init(&ctx);
    char chunk[1000];
    memset(chunk, 'a', sizeof chunk);
    for (int i = 0; i < 1000; i++) bb_sha256_update(&ctx, chunk, sizeof chunk);
    uint8_t digest[32];
    bb_sha256_final(&ctx, digest);
    bb_sha256_hex(digest, hex);
    assert(strcmp(hex, "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0") == 0);

    assert(bb_sha256_valid_hex(hex));
    hex[0] = 'C';
    assert(!bb_sha256_valid_hex(hex));
    assert(!bb_sha256_valid_hex("short"));

    assert(bb_crc32("123456789", 9) == 0xcbf43926u);
    assert(bb_crc32("", 0) == 0u);
}

static void write_u16_le(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xffu);
    p[1] = (uint8_t)((v >> 8) & 0xffu);
}

static void write_u32_le(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xffu);
    p[1] = (uint8_t)((v >> 8) & 0xffu);
    p[2] = (uint8_t)((v >> 16) & 0xffu);
    p[3] = (uint8_t)((v >> 24) & 0xffu);
}

static void test_zip_pack_parse_and_reject(void) {
    const uint8_t bin[] = {0x00, 0x01, 0x7f, 0x80, 0xff};
    const uint8_t txt[] = "pub fn add(a: int64, b: int64) -> int64\n";
    BbZipEntry unsorted[] = {
        {.path = "demo/lib.so", .data = bin, .size = sizeof bin, .mode = 0755},
        {.path = "demo/bluebird.toml", .data = (const uint8_t *)"format = 1\n", .size = 11, .mode = 0644},
        {.path = "demo/empty.txt", .data = (const uint8_t *)"", .size = 0, .mode = 0644},
        {.path = "demo/demo.bbi", .data = txt, .size = sizeof txt - 1, .mode = 0644},
    };
    BbZipEntry sorted[] = {unsorted[1], unsorted[3], unsorted[2], unsorted[0]};

    uint8_t *buf1 = NULL, *buf2 = NULL;
    size_t len1 = 0, len2 = 0;
    char err[256];

    assert(bb_zip_pack(unsorted, 4, &buf1, &len1, err, sizeof err));
    assert(bb_zip_pack(sorted, 4, &buf2, &len2, err, sizeof err));
    assert(len1 == len2);
    assert(memcmp(buf1, buf2, len1) == 0);

    BbZipArchive arc = {0};
    assert(bb_zip_parse(buf1, len1, &arc, err, sizeof err));
    assert(arc.count == 4);
    assert(strcmp(arc.entries[0].path, "demo/bluebird.toml") == 0);
    assert(strcmp(arc.entries[1].path, "demo/demo.bbi") == 0);
    assert(strcmp(arc.entries[2].path, "demo/empty.txt") == 0);
    assert(arc.entries[2].size == 0);
    assert(strcmp(arc.entries[3].path, "demo/lib.so") == 0);
    assert(arc.entries[3].size == sizeof bin);
    assert(memcmp(arc.entries[3].data, bin, sizeof bin) == 0);
    assert(arc.entries[3].mode == 0755);
    bb_zip_free(&arc);

    // Reject truncated archive.
    assert(!bb_zip_parse(buf1, len1 - 1, &arc, err, sizeof err));

    // Reject trailing garbage after EOCD.
    uint8_t *trailing = malloc(len1 + 1);
    assert(trailing != NULL);
    memcpy(trailing, buf1, len1);
    trailing[len1] = 0x42;
    assert(!bb_zip_parse(trailing, len1 + 1, &arc, err, sizeof err));
    free(trailing);

    // Reject CRC-32 tampering.
    uint8_t *bad_crc = malloc(len1);
    assert(bad_crc != NULL);
    memcpy(bad_crc, buf1, len1);
    // Flip a byte in the first local entry's payload (after 30 + len("demo/bluebird.toml")).
    bad_crc[30 + 18] ^= 0x01;
    assert(!bb_zip_parse(bad_crc, len1, &arc, err, sizeof err));
    free(bad_crc);

    // Reject unsupported compression method (DEFLATE = 8).
    uint8_t *bad_method = malloc(len1);
    assert(bad_method != NULL);
    memcpy(bad_method, buf1, len1);
    write_u16_le(bad_method + 8, 8);
    assert(!bb_zip_parse(bad_method, len1, &arc, err, sizeof err));
    free(bad_method);

    // Reject encrypted flag.
    uint8_t *bad_flag = malloc(len1);
    assert(bad_flag != NULL);
    memcpy(bad_flag, buf1, len1);
    write_u16_le(bad_flag + 6, 1);
    assert(!bb_zip_parse(bad_flag, len1, &arc, err, sizeof err));
    free(bad_flag);

    // Reject symlink external attributes in central directory.
    uint8_t *symlink_zip = malloc(len1);
    assert(symlink_zip != NULL);
    memcpy(symlink_zip, buf1, len1);
    // Find central directory offset from EOCD (last 22 bytes, offset +16).
    uint32_t cd_off = (uint32_t)symlink_zip[len1 - 6] |
                      ((uint32_t)symlink_zip[len1 - 5] << 8) |
                      ((uint32_t)symlink_zip[len1 - 4] << 16) |
                      ((uint32_t)symlink_zip[len1 - 3] << 24);
    write_u32_le(symlink_zip + cd_off + 38, (0120777u << 16));
    assert(!bb_zip_parse(symlink_zip, len1, &arc, err, sizeof err));
    free(symlink_zip);

    // Reject invalid entry paths on pack.
    const char *bad_paths[] = {
        "", "/abs/file", "a/../b", "../escape", "a/./b", "a\\b", "a//b", "trailing/",
    };
    for (size_t i = 0; i < sizeof bad_paths / sizeof bad_paths[0]; i++) {
        assert(!bb_zip_valid_entry_path(bad_paths[i]));
        BbZipEntry bad = {.path = (char *)bad_paths[i], .data = (const uint8_t *)"x", .size = 1, .mode = 0644};
        uint8_t *tmp = NULL;
        size_t tmp_len = 0;
        assert(!bb_zip_pack(&bad, 1, &tmp, &tmp_len, err, sizeof err));
    }

    // Reject duplicate paths on pack.
    BbZipEntry dup[] = {
        {.path = "demo/a.bb", .data = (const uint8_t *)"a", .size = 1, .mode = 0644},
        {.path = "demo/a.bb", .data = (const uint8_t *)"b", .size = 1, .mode = 0644},
    };
    uint8_t *tmp = NULL;
    size_t tmp_len = 0;
    assert(!bb_zip_pack(dup, 2, &tmp, &tmp_len, err, sizeof err));

    free(buf1);
    free(buf2);
}

static void test_project_and_lock_manifests(void) {
    char err[256];
    const char *valid_manifest =
        "# project config\n"
        "format = 1\n"
        "\n"
        "[project]\n"
        "name = \"demo_app\"\n"
        "version = \"0.1.0\"\n"
        "module_root = \"vendor/modules\"\n"
        "\n"
        "[dependencies.mathx]\n"
        "version = \"1.0.0\"\n"
        "path = \"../libs/mathx\"\n"
        "\n"
        "[dependencies.geom]\n"
        "version = \"1.2.3\"\n"
        "archive = \"archives/geom-1.2.3.bbpkg\"\n"
        "sha256 = \"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef\"\n"
        "\n"
        "[dependencies.remote_mod]\n"
        "version = \"2.0.0\"\n"
        "url = \"https://localhost:8443/remote_mod.bbpkg\"\n"
        "ca_bundle = \"certs/ca.pem\"\n";

    BbProjectManifest pm = {0};
    assert(bb_project_parse(valid_manifest, strlen(valid_manifest), &pm, err, sizeof err));
    assert(strcmp(pm.name, "demo_app") == 0);
    assert(strcmp(pm.version, "0.1.0") == 0);
    assert(strcmp(pm.module_root, "vendor/modules") == 0);
    assert(pm.dep_count == 3);
    assert(strcmp(pm.deps[0].name, "geom") == 0);
    assert(pm.deps[0].kind == BBPKG_SRC_ARCHIVE);
    assert(pm.deps[0].has_sha256);
    assert(strcmp(pm.deps[1].name, "mathx") == 0);
    assert(pm.deps[1].kind == BBPKG_SRC_PATH);
    assert(strcmp(pm.deps[2].name, "remote_mod") == 0);
    assert(pm.deps[2].kind == BBPKG_SRC_URL);
    assert(pm.deps[2].has_ca_bundle);

    // Project manifest formatting round-trip.
    char *pm_text = NULL;
    size_t pm_len = 0;
    assert(bb_project_format(&pm, &pm_text, &pm_len));
    BbProjectManifest pm2 = {0};
    assert(bb_project_parse(pm_text, pm_len, &pm2, err, sizeof err));
    assert(strcmp(pm2.name, pm.name) == 0);
    assert(strcmp(pm2.version, pm.version) == 0);
    assert(strcmp(pm2.module_root, pm.module_root) == 0);
    assert(pm2.dep_count == pm.dep_count);
    for (size_t i = 0; i < pm.dep_count; i++) {
        assert(strcmp(pm2.deps[i].name, pm.deps[i].name) == 0);
        assert(strcmp(pm2.deps[i].version, pm.deps[i].version) == 0);
        assert(pm2.deps[i].kind == pm.deps[i].kind);
        assert(strcmp(pm2.deps[i].source, pm.deps[i].source) == 0);
        assert(pm2.deps[i].has_sha256 == pm.deps[i].has_sha256);
        assert(strcmp(pm2.deps[i].sha256, pm.deps[i].sha256) == 0);
        assert(pm2.deps[i].has_ca_bundle == pm.deps[i].has_ca_bundle);
        assert(strcmp(pm2.deps[i].ca_bundle, pm.deps[i].ca_bundle) == 0);
    }
    bb_project_free(&pm2);
    free(pm_text);
    bb_project_free(&pm);

    // Default module_root when omitted.
    const char *minimal = "format = 1\n[project]\nname = \"app\"\nversion = \"1.0.0\"\n";
    assert(bb_project_parse(minimal, strlen(minimal), &pm, err, sizeof err));
    assert(strcmp(pm.module_root, ".bbpkg/modules") == 0);
    assert(pm.dep_count == 0);
    bb_project_free(&pm);

    // Manifest rejections.
    const char *bad_manifests[] = {
        // Missing format
        "[project]\nname = \"app\"\nversion = \"1.0.0\"\n",
        // Unsupported format
        "format = 2\n[project]\nname = \"app\"\nversion = \"1.0.0\"\n",
        // Reserved project name
        "format = 1\n[project]\nname = \"std\"\nversion = \"1.0.0\"\n",
        // Invalid version (leading zero)
        "format = 1\n[project]\nname = \"app\"\nversion = \"01.0.0\"\n",
        // Parent escape in module_root
        "format = 1\n[project]\nname = \"app\"\nversion = \"1.0.0\"\nmodule_root = \"../out\"\n",
        // Unknown key
        "format = 1\n[project]\nname = \"app\"\nversion = \"1.0.0\"\nextra = \"x\"\n",
        // Duplicate dependency table
        "format = 1\n[project]\nname = \"app\"\nversion = \"1.0.0\"\n"
        "[dependencies.a]\nversion = \"1.0.0\"\npath = \"a\"\n"
        "[dependencies.a]\nversion = \"1.0.0\"\npath = \"b\"\n",
        // Two source keys
        "format = 1\n[project]\nname = \"app\"\nversion = \"1.0.0\"\n"
        "[dependencies.a]\nversion = \"1.0.0\"\npath = \"a\"\narchive = \"a.bbpkg\"\n",
        // Missing source key
        "format = 1\n[project]\nname = \"app\"\nversion = \"1.0.0\"\n"
        "[dependencies.a]\nversion = \"1.0.0\"\n",
        // ca_bundle with non-https URL
        "format = 1\n[project]\nname = \"app\"\nversion = \"1.0.0\"\n"
        "[dependencies.a]\nversion = \"1.0.0\"\nurl = \"http://127.0.0.1:8080/a.bbpkg\"\nca_bundle = \"ca.pem\"\n",
        // Uppercase sha256
        "format = 1\n[project]\nname = \"app\"\nversion = \"1.0.0\"\n"
        "[dependencies.a]\nversion = \"1.0.0\"\narchive = \"a.bbpkg\"\n"
        "sha256 = \"0123456789ABCDEF0123456789abcdef0123456789abcdef0123456789abcdef\"\n",
        // Invalid UTF-8
        "format = 1\n# \xff\n[project]\nname = \"app\"\nversion = \"1.0.0\"\n",
    };
    for (size_t i = 0; i < sizeof bad_manifests / sizeof bad_manifests[0]; i++) {
        assert(!bb_project_parse(bad_manifests[i], strlen(bad_manifests[i]), &pm, err, sizeof err));
    }

    // Lockfile round-trip.
    BbLockEntry entries[2] = {
        {
            .name = "zeta",
            .version = "1.0.0",
            .kind = BBPKG_SRC_PATH,
            .source = "../zeta",
            .tree_sha256 = "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",
            .has_sha256 = false,
        },
        {
            .name = "alpha",
            .version = "2.1.0",
            .kind = BBPKG_SRC_ARCHIVE,
            .source = "alpha.bbpkg",
            .sha256 = "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb",
            .tree_sha256 = "cccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccc",
            .has_sha256 = true,
        },
    };
    BbLockfile lock = {.module_root = ".bbpkg/modules", .entries = entries, .count = 2};
    char *formatted = NULL;
    size_t formatted_len = 0;
    assert(bb_lock_format(&lock, &formatted, &formatted_len));

    BbLockfile parsed = {0};
    assert(bb_lock_parse(formatted, formatted_len, &parsed, err, sizeof err));
    assert(strcmp(parsed.module_root, ".bbpkg/modules") == 0);
    assert(parsed.count == 2);
    // Sorted order: alpha before zeta.
    assert(strcmp(parsed.entries[0].name, "alpha") == 0);
    assert(parsed.entries[0].has_sha256);
    assert(strcmp(parsed.entries[0].sha256, entries[1].sha256) == 0);
    assert(strcmp(parsed.entries[1].name, "zeta") == 0);
    assert(!parsed.entries[1].has_sha256);
    bb_lock_free(&parsed);
    free(formatted);

    // Reject lockfile missing archive sha256.
    const char *bad_lock =
        "format = 1\nmodule_root = \".bbpkg/modules\"\n"
        "[package.alpha]\nversion = \"1.0.0\"\nsource_kind = \"archive\"\nsource = \"a.bbpkg\"\n"
        "tree_sha256 = \"cccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccc\"\n";
    assert(!bb_lock_parse(bad_lock, strlen(bad_lock), &parsed, err, sizeof err));
}

int main(void) {
    test_sha256_and_crc32();
    test_zip_pack_parse_and_reject();
    test_project_and_lock_manifests();
    return 0;
}
