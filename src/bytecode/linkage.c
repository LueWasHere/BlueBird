#include "bytecode/internal.h"
#include "core/version.h"
#include <string.h>

static char *string(BBImage *b, Reader *r, bool version) {
    Constant c = b->pool[name_id(b, word(b, r))];
    if (c.length >= 128) reject(b, "native name too long");
    char *s = allocate(b, c.length+1, 1);
    memcpy(s, b->bytes+c.start, c.length);
    if (version) {
        if (!valid_version(s)) reject(b, "invalid module version");
    } else {
        if (strspn(s, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_0123456789") != c.length ||
            (*s >= '0' && *s <= '9') || !strcmp(s, "init")) reject(b, "invalid native name");
    }
    return s;
}

static Id count(BBImage *b, Reader *r) {
    Id n = word(b, r);
    if (n > MAX_SLOTS || n > (r->end-r->pos)/12) reject(b, "invalid native table size");
    return n;
}

static Id type(BBImage *b, Reader *r, bool result) {
    Id t = word(b,r);
    if ((!t || t > 17) && t != 20 && t != 25 && t != 26 && !(result && t == NONE))
        reject(b, "invalid external type");
    return t;
}

static bool equal(BBImage *b, Signature *x, Signature *y) {
    charge(b,1);
    if (x->arity != y->arity || x->result != y->result || x->effect != y->effect) return false;
    for (Id i = 0; i < x->arity; i++) {
        charge(b,1);
        Parameter a = x->params[i], d = y->params[i];
        if (a.mode != d.mode || a.type != d.type || strcmp(a.name,d.name)) return false;
    }
    return true;
}

void read_linkage(BBImage *b) {
    if (b->minor < 2) return;
    Reader r = b->sections[9];
    Id n = count(b,&r);
    Signature *s = allocate(b,n,sizeof *s);
    for (Id i = 0; i < n; i++) {
        Signature *f = &s[i];
        f->arity = count(b,&r);
        f->params = allocate(b,f->arity,sizeof(Parameter));
        for (Id j = 0; j < f->arity; j++) {
            Parameter *p = &f->params[j];
            p->name = string(b,&r,false);
            p->type = type(b,&r,false);
            p->mode = word(b,&r);
            if (p->mode > 1) reject(b,"invalid parameter mode");
            charge(b,j);
            for (Id k = 0; k < j; k++)
                if (!strcmp(p->name,f->params[k].name)) reject(b,"duplicate parameter");
        }
        f->result = type(b,&r,true);
        f->effect = word(b,&r);
        if (f->effect && !is_error(b,f->effect)) reject(b,"invalid external effect");
        for (Id j = 0; j < i; j++)
            if (equal(b,f,&s[j])) reject(b,"duplicate signature");
    }
    if (r.pos != r.end) reject(b,"trailing signature data");
    r = b->sections[10];
    Id modules = count(b,&r);
    if (modules > MAX_PROVIDERS) reject(b,"too many native modules");
    Provider *m = allocate(b,modules,sizeof *m);
    for (Id i = 0; i < modules; i++) {
        m[i].name = string(b,&r,false);
        m[i].version = string(b,&r,true);
        Id abi = word(b,&r);
        m[i].abi_minor = abi >> 16;
        if ((abi != (1u << 16) && abi != (2u << 16) && abi != (3u << 16)) ||
            (i && strcmp(m[i-1].name,m[i].name) >= 0))
            reject(b,"invalid module order or ABI");
    }
    if (r.pos != r.end) reject(b,"trailing module data");
    r = b->sections[11];
    b->externals = count(b,&r);
    b->external = allocate(b,b->externals,sizeof(External));
    Id next = 0, used = 0;
    for (Id i = 0; i < b->externals; i++) {
        External *e = &b->external[i];
        Id id = word(b,&r);
        if (id >= modules || id > used || id+1 < used) reject(b,"invalid external module");
        e->module = &m[id];
        e->name = string(b,&r,false);
        if (id == used) used++;
        else if (strcmp(e[-1].name,e->name) >= 0) reject(b,"invalid external order");
        e->module->count++;
        Id sig = word(b,&r);
        if (sig >= n || sig > next) reject(b,"invalid external signature");
        if (sig == next) next++;
        e->signature = &s[sig];
        Id abi_minor = e->module->abi_minor;
        if (abi_minor < 3) {
            Id result = e->signature->result;
            if (result == 26) reject(b, "bytes result requires ABI 0.3");
            if (result == 25 && abi_minor == 1)
                reject(b, "resource result requires ABI 0.2");
            charge(b, e->signature->arity);
            for (Id j = 0; j < e->signature->arity; j++) {
                Id parameter = e->signature->params[j].type;
                if (parameter == 26) reject(b, "bytes parameter requires ABI 0.3");
                if (parameter == 25 && abi_minor == 1)
                    reject(b, "resource parameter requires ABI 0.2");
            }
        }
    }
    if (used != modules || next != n || r.pos != r.end) reject(b,"invalid external table");
}
