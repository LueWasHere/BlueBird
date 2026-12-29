#define _POSIX_C_SOURCE 200809L
#include "core/numeric.h"
#include "cli/listing.h"
#include "cli/output.h"
#include "vm/slots.h"
#include <inttypes.h>
#include <stdlib.h>
#include <string.h>

/* Only verified images reach these readers. Keep names and string payloads
   on one line even when they contain NUL, terminal escapes or newlines. */
static void quoted(FILE *out, const unsigned char *bytes, Id length) {
    fputc('"', out);
    for (Id i = 0; i < length; i++) {
        unsigned c = bytes[i];
        switch (c) {
        case '"': case '\\': fputc('\\', out); fputc(c, out); break;
        case '\n': fputs("\\n", out); break;
        case '\r': fputs("\\r", out); break;
        case '\t': fputs("\\t", out); break;
        default:
            if (c < 32 || c >= 127) fprintf(out, "\\x%02x", c);
            else fputc(c, out);
        }
    }
    fputc('"', out);
}

static void name(FILE *out, BBImage *b, Id index) {
    Constant c = b->pool[index];
    quoted(out, b->bytes + c.start, c.length);
}

static void type(FILE *out, Id t) {
    static const char *const types[] = {
        "any", "bool", "int8", "int16", "int32", "int64", "Uint8", "Uint16",
        "Uint32", "Uint64", "float32", "float64", "Ufloat32", "Ufloat64",
        "char", "string", "list", "dict", "Error", "class", "callable", [25]="resource", [26]="bytes"
    };
    if (t == NONE) fputs("none", out);
    else if (t >= 256) fprintf(out, "type%u", t);
    else fputs(types[t], out);
}

static void constants(FILE *out, BBImage *b) {
    for (Id i = 0; i < b->constants; i++) {
        Scalar v = bb_constant(b, i);
        fprintf(out, ".const %%%u ", i);
        type(out, b->pool[i].tag);
        fputs(" = ", out);
        switch (v.type) {
        case SIGNED: fprintf(out, "%" PRId64, v.i); break;
        case UNSIGNED: fprintf(out, "%" PRIu64, v.u); break;
        case BOOLEAN: fputs(v.i ? "true" : "false", out); break;
        case FLOATING: {
            char value[64];
            if (render_decimal(value, sizeof value, 17, v.real) < 0) reject(b, "float formatting failed");
            fputs(value, out);
            break;
        }
        case STRING: quoted(out, v.text, v.length); break;
        }
        fputc('\n', out);
    }
}

static void directory(FILE *out, BBImage *b) {
    static const char *const names[] = {
        "", "CONST", "TYPE", "GLOBAL", "FUNC", "CLASS", "CODE", "EXCP", "DEBUG",
        "SIGNATURE", "MODULE", "EXTERNAL"
    };
    Reader header = {12, 32};
    Id count = word(b, &header);
    Id offset = word(b, &header);
    word(b, &header);
    // Verified files are capped at 16 MiB. The upper halves of file
    // offsets and sizes have already been checked to be zero.
    Id size = word(b, &header);
    fprintf(out, "BBVM 0.%u  |  %u bytes  |  entry fn%u  |  debug %s\n", b->minor, size, b->entry,
            b->sections[8].pos ? "present" : "absent");
    fprintf(out, "Constants %u   Types %u   Globals %u   Functions %u   Classes %u   Handlers %u\n",
            b->constants, b->types, b->globals, b->functions, b->classes, b->handlers);
    Id cached = 0;
    for (Id i = 0; i < b->functions; i++) if (b->fn[i].ins) cached++;
    fprintf(out, "Decoded cache: %u/%u functions, %zu/%u bytes including constants\n",
            (unsigned)cached, (unsigned)b->functions, (size_t)b->cached_bytes, (unsigned)MAX_FILE);
    fputs("\nSection       ID   Offset     Bytes   Status\n", out);
    Reader r = {offset, offset+count*24};
    for (Id i = 0; i < count; i++) {
        Id id = word(b, &r);
        Id flags = word(b, &r);
        Id start = word(b, &r);
        word(b, &r);
        Id bytes = word(b, &r);
        word(b, &r);
        fprintf(out, "%-7s %8u %8u %9u   %s\n", id <= (b->minor == 2 ? 11u : 8u) ? names[id] : "UNKNOWN", id,
                start, bytes, flags ? "required" : "optional");
    }
}

static void metadata(FILE *out, BBImage *b) {
    for (Id i = 0; i < b->externals; i++) {
        External e = b->external[i];
        fprintf(out, ".external ext%u %s@%s.%s(", i, e.module->name, e.module->version, e.name);
        for (Id j = 0; j < e.signature->arity; j++) {
            Parameter a = e.signature->params[j];
            fprintf(out, "%s%s: %s", j ? ", " : "", a.name, a.mode ? "ref " : "");
            type(out, a.type);
        }
        fputs(") -> ", out);
        type(out, e.signature->result);
        fprintf(out, " effect %u abi 0.%u\n", e.signature->effect, e.module->abi_minor);
    }
    for (Id i = 0; i < b->types; i++) {
        Named t = b->named[i];
        fprintf(out, ".type type%u ", i+256);
        name(out, b, t.name);
        if (t.kind == 1) fprintf(out, " class%u\n", t.owner);
        else fputs(" error\n", out);
    }
    for (Id i = 0; i < b->globals; i++) {
        fprintf(out, ".global $%u ", i);
        name(out, b, b->global_names[i]);
        fputc(' ', out);
        type(out, b->global[i].type);
        fputs(b->global[i].flags ? " imut\n" : "\n", out);
    }
    for (Id i = 0; i < b->classes; i++) {
        Class c = b->class[i];
        fprintf(out, ".class class%u ", i);
        name(out, b, b->named[c.type-256].name);
        for (Id j = 0; j < c.count; j++) fprintf(out, " base=class%u", c.bases[j]);
        fputc('\n', out);
        for (Id j = 0; j < c.fields; j++) {
            fputs("    .field ", out);
            name(out, b, c.names[j]);
            fputc(' ', out);
            type(out, c.field[j].type);
            if (c.field[j].flags & 1) fputs(" imut", out);
            if (c.field[j].flags & 2) fputs(" private", out);
            fputc('\n', out);
        }
        for (Id j = 0; j < c.methods; j++) fprintf(out, "    .method fn%u\n", c.functions[j]);
    }
    for (Id i = 0; i < b->handlers; i++) {
        Handler h = b->handler[i];
        fprintf(out, ".catch fn%u [%u,%u) ", h.fn, h.start, h.end);
        type(out, h.type);
        fprintf(out, " -> :L%u @%u\n", h.target, h.dest);
    }
}

static void debug(FILE *out, BBImage *b, bool assembly) {
    Reader r = b->sections[8];
    if (!r.pos) return;
    Id files = word(b, &r);
    for (Id i = 0; i < files; i++) {
        Id path = word(b, &r);
        Id source = word(b, &r);
        fprintf(out, ".file %u ", i);
        name(out, b, path);
        if (source != ABSENT) fprintf(out, " source=%%%u", source);
        fputc('\n', out);
    }
    Id rows = word(b, &r);
    for (Id i = 0; i < rows; i++) {
        Id fn = word(b, &r);
        Id pc = word(b, &r);
        Id file = word(b, &r);
        Id line = word(b, &r);
        Id column = word(b, &r);
        if (assembly) fprintf(out, ".loc fn%u %u file%u %u %u\n", fn, pc, file, line, column);
    }
    Id symbols = word(b, &r);
    if (!assembly) fprintf(out, "Debug locations %u   Symbols %u\n", rows, symbols);
    for (Id i = 0; assembly && i < symbols; i++) {
        Id fn = word(b, &r);
        Id slot = word(b, &r);
        Id start = word(b, &r);
        Id end = word(b, &r);
        fprintf(out, ".symbol fn%u @%u [%u,%u) ", fn, slot, start, end);
        name(out, b, word(b, &r));
        fputc('\n', out);
    }
}

static void operand(FILE *out, char kind, Id x, Id mode, Id op) {
    if (kind == 'Q' && x == ABSENT) { fputc('_', out); return; }
    if (strchr("DQLS", kind)) {
        if (mode == 3) {
            int64_t n = x <= INT32_MAX ? (int64_t)x : (int64_t)x - INT64_C(4294967296);
            fprintf(out, "#%" PRId64, n);
        } else if (!mode && kind == 'L' && (op == 3 || op == 0x80 || op == 0x82))
            fprintf(out, "&%u", x);
        else fprintf(out, "%c%u", "@$%"[mode], x);
        return;
    }
    switch (kind) {
    case 'E': fprintf(out, "ext%u", x); break;
    case 'F': fprintf(out, "fn%u", x); break;
    case 'G': fprintf(out, "$%u", x); break;
    case 'C': case 'B': fprintf(out, "class%u", x); break;
    case 'M': fprintf(out, "%%%u", x); break;
    case 'J': fprintf(out, ":L%u", x); break;
    case 'T': type(out, x); break;
    case 'K': case 'V': fprintf(out, "%u", x); break;
    }
}

/* First pass collects branch labels. Second pass emits the instruction
   using the same layout table as verification and execution. */
static Id instructions(FILE *out, BBImage *b, Function *f, unsigned char *labels) {
    size_t start = b->sections[6].pos + f->start;
    Reader r = {start, start + f->length};
    Id count = 0;
    while (r.pos < r.end) {
        Id pc = r.pos - start;
        Id op = read_le(b, &r, 1);
        Id modes = read_le(b, &r, 1);
        Opcode spec = bb_opcodes[op];
        if (out) {
            if (labels[pc]) fprintf(out, ":L%u\n", pc);
            fprintf(out, "    %s", spec.name);
        }
        bool external = false;
        for (const char *p = spec.layout; *p; p++) {
            Id x = read_le(b, &r, *p == 'V' ? 2 : 4);
            if (*p == 'K') external = x;
            if (*p == 'J' && labels) labels[x] = 1;
            if (out) fputs(p == spec.layout ? " " : ", ", out);
            if (*p == 'A') {
                Id length = read_le(b, &r, 2);
                if (out) fprintf(out, "@%u, %u", x, length);
            } else if (out) operand(out, external && *p == 'F' ? 'E' : *p, x, modes & 3, op);
            if (strchr("DQLS", *p)) modes >>= 2;
        }
        if (out) fprintf(out, "    ; pc %u%s\n", pc, op == 0xc0 ? "  print" : "");
        count++;
    }
    return count;
}

static bool render(FILE *out, BBImage *b, bool assembly) {
    size_t length = b->sections[6].end - b->sections[6].pos;
    unsigned char *targets = assembly ? calloc(length, 1) : NULL;
    if (assembly && !targets) { perror("disasm"); return false; }
    if (assembly) {
        fprintf(out, ".bbvm 0.%u\n.entry fn%u\n\n", b->minor, b->entry);
        constants(out, b);
        for (Id i = 0; i < b->handlers; i++) {
            Handler h = b->handler[i];
            targets[b->fn[h.fn].start + h.target] = 1;
        }
    } else directory(out, b);
    if (b->types || b->globals || b->classes || b->handlers || b->sections[8].pos) fputc('\n', out);
    metadata(out, b);
    debug(out, b, assembly);
    for (Id i = 0; i < b->functions; i++) {
        Function *f = b->fn+i;
        unsigned char *labels = targets ? targets+f->start : NULL;
        Id count = instructions(NULL, b, f, labels);
        fprintf(out, "\n.function fn%u ", i);
        name(out, b, f->name);
        fprintf(out, " arity=%u slots=%u result=", f->arity, f->slots);
        type(out, f->result);
        if (f->owner != ABSENT) fprintf(out, " owner=class%u", f->owner);
        if (f->flags & 1) fputs(" instance", out);
        if (f->flags & 2) fputs(" private", out);
        if (f->flags & 4) fputs(" constructor", out);
        if (f->flags & 8) fputs(" initializer", out);
        if (f->effect) { fputs(" throws=", out); type(out, f->effect); }
        fprintf(out, "    ; code +%u, %u bytes, %u instructions\n", f->start, f->length, count);
        if (!assembly) continue;
        for (Id j = 0; j < f->slots; j++) {
            Binding slot = f->slot[j];
            if (!slot.type && !slot.flags) continue;
            fprintf(out, "    .slot @%u ", j);
            type(out, slot.type);
            fputs(slot.flags & 2 ? " ref\n" : slot.flags ? " imut\n" : "\n", out);
        }
        instructions(out, b, f, labels);
        fputs(".end\n", out);
    }
    free(targets);
    return !ferror(out);
}

int list_image(const char *input, const char *output, bool assembly) {
    char error[256];
    BBImage *b = bb_load(input, error, sizeof error);
    if (!b) { fprintf(stderr, "%s: BBVM: %s\n", input, error); return 1; }
    if (output && !strcmp(output, "-")) output = NULL;
    OutputFile file;
    if (output && !open_output(&file, input, output)) { bb_free(b); return 1; }
    FILE *stream = output ? file.stream : stdout;
    bool ok = render(stream, b, assembly);
    if (output ? fclose(stream) : fflush(stream)) ok = false;
    bb_free(b);
    if (!ok) fprintf(stderr, "Cannot write bytecode listing\n");
    return output ? finish_output(&file, ok) : !ok;
}
