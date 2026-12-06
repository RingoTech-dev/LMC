/*
 * LMC - un langage de programmation simple, en français.
 * Interpréteur autonome : un seul fichier, aucune dépendance.
 *
 * Compiler :  cc -O2 -o lmc lmc.c -lm
 * Utiliser :  lmc mon_programme.lmc     (ou lmc tout seul pour le mode interactif)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <math.h>
#include <setjmp.h>
#include <time.h>
#include <ctype.h>
#ifdef _WIN32
#include <windows.h>
#endif

#define VERSION "2.2.0"

/* ───────────── Outils ───────────── */
static void *xmalloc(size_t n) {
    void *p = calloc(1, n ? n : 1);
    if (!p) { fprintf(stderr, "Out of memory\n"); exit(1); }
    return p;
}
static void *xrealloc(void *p, size_t n) {
    p = realloc(p, n ? n : 1);
    if (!p) { fprintf(stderr, "Out of memory\n"); exit(1); }
    return p;
}
static char *xstrndup(const char *s, size_t n) {
    char *r = xmalloc(n + 1); memcpy(r, s, n); r[n] = 0; return r;
}
static char *xstrdup(const char *s) { return xstrndup(s, strlen(s)); }

typedef struct { char *s; size_t n, cap; } SB;
static void sb_addn(SB *b, const char *s, size_t n) {
    if (b->n + n + 1 > b->cap) {
        b->cap = (b->n + n + 1) * 2;
        b->s = xrealloc(b->s, b->cap);
    }
    memcpy(b->s + b->n, s, n); b->n += n; b->s[b->n] = 0;
}
static void sb_add(SB *b, const char *s) { sb_addn(b, s, strlen(s)); }
static char *sb_take(SB *b) { if (!b->s) return xstrdup(""); return b->s; }

/* ───────────── Erreurs ───────────── */
static jmp_buf err_jmp;
static int err_incomplete;
static char err_msg[1024];

static _Noreturn void erreur(int ligne, const char *fmt, ...) {
    char tmp[900];
    va_list ap; va_start(ap, fmt); vsnprintf(tmp, sizeof tmp, fmt, ap); va_end(ap);
    if (ligne > 0) snprintf(err_msg, sizeof err_msg, "Error line %d: %s", ligne, tmp);
    else snprintf(err_msg, sizeof err_msg, "Error: %s", tmp);
    longjmp(err_jmp, 1);
}

/* ───────────── Lecture du clavier (UTF-8, Windows compris) ───────────── */
static char *lire_ligne(void) {
#ifdef _WIN32
    HANDLE h = GetStdHandle(STD_INPUT_HANDLE);
    DWORD mode;
    if (GetConsoleMode(h, &mode)) {
        wchar_t wb[4096]; DWORD lus = 0;
        if (!ReadConsoleW(h, wb, 4095, &lus, NULL) || lus == 0) return NULL;
        wb[lus] = 0;
        while (lus > 0 && (wb[lus - 1] == L'\n' || wb[lus - 1] == L'\r')) wb[--lus] = 0;
        if (lus == 1 && wb[0] == 26) return NULL; /* Ctrl+Z */
        int len = WideCharToMultiByte(CP_UTF8, 0, wb, -1, NULL, 0, NULL, NULL);
        char *r = xmalloc(len + 1);
        WideCharToMultiByte(CP_UTF8, 0, wb, -1, r, len, NULL, NULL);
        return r;
    }
#endif
    SB b = {0}; int c, lu = 0;
    while ((c = getchar()) != EOF) {
        lu = 1;
        if (c == '\n') break;
        if (c != '\r') { char ch = (char)c; sb_addn(&b, &ch, 1); }
    }
    if (!lu) return NULL;
    return sb_take(&b);
}

/* ───────────── Lexer ───────────── */
enum { T_NUM, T_STR, T_NAME, T_KW, T_SYM, T_NL, T_EOF };
typedef struct { int type; char *text; double num; int line; } Tok;
static Tok *toks; static int ntoks, captoks;

static const char *MOTS_CLES[] = {
    "print", "write", "ask", "if", "then", "else", "end", "while",
    "do", "for", "each", "in", "from", "to", "step", "function", "return",
    "and", "or", "not", "true", "false", "nothing", "stop", "continue", "is",
    "repeat", "times", "every", "frame", NULL
};
static int est_mot_cle(const char *s) {
    for (int i = 0; MOTS_CLES[i]; i++) if (!strcmp(MOTS_CLES[i], s)) return 1;
    return 0;
}
static void pousser(int type, char *text, double num, int line) {
    if (ntoks == captoks) { captoks = captoks ? captoks * 2 : 256; toks = xrealloc(toks, sizeof(Tok) * captoks); }
    toks[ntoks].type = type; toks[ntoks].text = text; toks[ntoks].num = num; toks[ntoks].line = line;
    ntoks++;
}
static int car_mot(unsigned char c) { return isalnum(c) || c == '_' || c >= 0x80; }

static void decouper(const char *src) {
    int i = 0, line = 1, prof = 0;
    ntoks = 0;
    if ((unsigned char)src[0] == 0xEF && (unsigned char)src[1] == 0xBB && (unsigned char)src[2] == 0xBF) i = 3;
    while (src[i]) {
        unsigned char c = (unsigned char)src[i];
        if (c == '\n') { if (prof == 0) pousser(T_NL, NULL, 0, line); line++; i++; }
        else if (c == ' ' || c == '\t' || c == '\r') i++;
        else if (c == '#') { while (src[i] && src[i] != '\n') i++; }
        else if (isdigit(c)) {
            int s = i;
            while (isdigit((unsigned char)src[i]) || (src[i] == '.' && isdigit((unsigned char)src[i + 1]))) i++;
            char *t = xstrndup(src + s, i - s);
            pousser(T_NUM, t, strtod(t, NULL), line);
        }
        else if (c == '"' || c == '\'') {
            char q = (char)c; int debut = line; SB b = {0}; i++;
            while (src[i] && src[i] != q) {
                if (src[i] == '\\' && src[i + 1]) {
                    char e = src[i + 1];
                    char r = e == 'n' ? '\n' : e == 't' ? '\t' : e;
                    sb_addn(&b, &r, 1); i += 2;
                } else {
                    if (src[i] == '\n') line++;
                    sb_addn(&b, &src[i], 1); i++;
                }
            }
            if (!src[i]) erreur(debut, "unclosed text (a quote is missing)");
            i++;
            pousser(T_STR, sb_take(&b), 0, debut);
        }
        else if (car_mot(c)) {
            int s = i;
            while (src[i] && car_mot((unsigned char)src[i])) i++;
            char *w = xstrndup(src + s, i - s);
            pousser(est_mot_cle(w) ? T_KW : T_NAME, w, 0, line);
        }
        else {
            static const char *doubles[] = {"==", "!=", "<=", ">=", NULL};
            int ok = 0;
            for (int k = 0; doubles[k]; k++)
                if (!strncmp(src + i, doubles[k], 2)) { pousser(T_SYM, xstrdup(doubles[k]), 0, line); i += 2; ok = 1; break; }
            if (!ok) {
                if (strchr("+-*/%<>=()[],", c)) {
                    if (c == '(' || c == '[') prof++;
                    if ((c == ')' || c == ']') && prof > 0) prof--;
                    pousser(T_SYM, xstrndup(src + i, 1), 0, line); i++;
                } else {
                    erreur(line, "unknown character '%c'", c);
                }
            }
        }
    }
    pousser(T_NL, NULL, 0, line);
    pousser(T_EOF, NULL, 0, line);
}

/* ───────────── Arbre du programme ───────────── */
enum {
    N_BLOC, N_AFFICHER, N_DEMANDER, N_SI, N_TANTQUE, N_POUR, N_POURCHAQUE, N_REPETER, N_IMAGE,
    N_FONCTION, N_RETOURNER, N_ARRETER, N_CONTINUER, N_AFFECTER, N_AFFECTER_INDEX, N_EXPR,
    N_NOMBRE, N_TEXTE, N_VRAI, N_FAUX, N_RIEN, N_VAR, N_LISTE, N_BINAIRE, N_MOINS, N_NON,
    N_ET, N_OU, N_APPEL, N_INDEX
};
enum { OP_ADD = 1, OP_SUB, OP_MUL, OP_DIV, OP_MOD, OP_EQ, OP_NE, OP_LT, OP_GT, OP_LE, OP_GE };

typedef struct Node Node;
struct Node {
    int k, line, op;
    double num; char *s;
    Node *a, *b, *c, *d;
    Node **v; int n;
    char **noms; int nn;
};
static Node *noeud(int k, int line) { Node *x = xmalloc(sizeof *x); x->k = k; x->line = line; return x; }
static void ajouter_fils(Node *x, Node *c) { x->v = xrealloc(x->v, sizeof(Node *) * (x->n + 1)); x->v[x->n++] = c; }

/* ───────────── Parser ───────────── */
static int p;
static Tok *cur(void) { return &toks[p]; }
static Tok *avancer(void) { return &toks[p++]; }
static int mot(const char *w) { return toks[p].type == T_KW && !strcmp(toks[p].text, w); }
static int sym(const char *s) { return toks[p].type == T_SYM && !strcmp(toks[p].text, s); }
static const char *decrire(Tok *t) {
    if (t->type == T_NL) return "end of line";
    if (t->type == T_EOF) return "end of file";
    return t->text;
}
static void attendu(const char *w) {
    if (cur()->type == T_EOF) err_incomplete = 1;
    erreur(cur()->line, "expected '%s' but found '%s'", w, decrire(cur()));
}
static void attendre_mot(const char *w) { if (!mot(w)) attendu(w); avancer(); }
static void attendre_sym(const char *s) { if (!sym(s)) attendu(s); avancer(); }
static char *attendre_nom(void) { if (cur()->type != T_NAME) attendu("a name"); return avancer()->text; }
static void sauter_lignes(void) { while (cur()->type == T_NL) avancer(); }

static Node *expression(void);
static Node *instruction(void);

static Node *bloc(const char *f1, const char *f2) {
    Node *b = noeud(N_BLOC, cur()->line);
    sauter_lignes();
    while (!mot(f1) && !(f2 && mot(f2))) {
        if (cur()->type == T_EOF) { err_incomplete = 1; erreur(cur()->line, "missing '%s' to close the block", f1); }
        ajouter_fils(b, instruction());
        sauter_lignes();
    }
    return b;
}

static Node *instr_si(void) {
    Node *n = noeud(N_SI, avancer()->line);
    n->a = expression();
    attendre_mot("then");
    n->b = bloc("end", "else");
    if (mot("else")) {
        avancer();
        if (mot("if")) { n->c = noeud(N_BLOC, cur()->line); ajouter_fils(n->c, instr_si()); return n; }
        n->c = bloc("end", NULL);
    }
    attendre_mot("end");
    return n;
}

static Node *instruction(void) {
    int l = cur()->line;
    if (mot("print") || mot("write")) {
        avancer();
        Node *n = noeud(N_AFFICHER, l);
        ajouter_fils(n, expression());
        while (sym(",")) { avancer(); ajouter_fils(n, expression()); }
        return n;
    }
    if (mot("ask")) {
        avancer();
        Node *n = noeud(N_DEMANDER, l);
        n->s = attendre_nom();
        if (cur()->type != T_NL) n->a = expression();
        return n;
    }
    if (mot("if")) return instr_si();
    if (mot("while")) {
        avancer();
        Node *n = noeud(N_TANTQUE, l);
        n->a = expression(); attendre_mot("do");
        n->b = bloc("end", NULL); avancer();
        return n;
    }
    if (mot("every")) {
        avancer(); attendre_mot("frame"); attendre_mot("do");
        Node *n = noeud(N_IMAGE, l);
        n->b = bloc("end", NULL); avancer();
        return n;
    }
    if (mot("repeat")) {
        avancer();
        Node *n = noeud(N_REPETER, l);
        n->a = expression(); attendre_mot("times");
        n->b = bloc("end", NULL); avancer();
        return n;
    }
    if (mot("for")) {
        avancer();
        if (mot("each")) {
            avancer();
            Node *n = noeud(N_POURCHAQUE, l);
            n->s = attendre_nom(); attendre_mot("in");
            n->a = expression(); attendre_mot("do");
            n->b = bloc("end", NULL); avancer();
            return n;
        }
        Node *n = noeud(N_POUR, l);
        n->s = attendre_nom(); attendre_mot("from");
        n->a = expression(); attendre_mot("to");
        n->b = expression();
        if (mot("step")) { avancer(); n->c = expression(); }
        attendre_mot("do");
        n->d = bloc("end", NULL); avancer();
        return n;
    }
    if (mot("function")) {
        avancer();
        Node *n = noeud(N_FONCTION, l);
        n->s = attendre_nom();
        attendre_sym("(");
        if (!sym(")")) {
            do {
                if (sym(",")) avancer();
                n->noms = xrealloc(n->noms, sizeof(char *) * (n->nn + 1));
                n->noms[n->nn++] = attendre_nom();
            } while (sym(","));
        }
        attendre_sym(")");
        n->a = bloc("end", NULL); avancer();
        return n;
    }
    if (mot("return")) {
        avancer();
        Node *n = noeud(N_RETOURNER, l);
        if (cur()->type != T_NL) n->a = expression();
        return n;
    }
    if (mot("stop")) { avancer(); return noeud(N_ARRETER, l); }
    if (mot("continue")) { avancer(); return noeud(N_CONTINUER, l); }

    Node *e = expression();
    if (sym("=")) {
        avancer();
        Node *v = expression();
        if (e->k == N_VAR) { Node *n = noeud(N_AFFECTER, l); n->s = e->s; n->a = v; return n; }
        if (e->k == N_INDEX) { Node *n = noeud(N_AFFECTER_INDEX, l); n->a = e->a; n->b = e->b; n->c = v; return n; }
        erreur(l, "you can only assign to a variable or a list item");
    }
    Node *n = noeud(N_EXPR, l); n->a = e;
    return n;
}

static Node *ou_expr(void);
static Node *expression(void) { return ou_expr(); }

static Node *non_expr(void);
static Node *et_expr(void) {
    Node *g = non_expr();
    while (mot("and")) { Node *n = noeud(N_ET, avancer()->line); n->a = g; n->b = non_expr(); g = n; }
    return g;
}
static Node *ou_expr(void) {
    Node *g = et_expr();
    while (mot("or")) { Node *n = noeud(N_OU, avancer()->line); n->a = g; n->b = et_expr(); g = n; }
    return g;
}
static Node *comparaison(void);
static Node *non_expr(void) {
    if (mot("not")) { Node *n = noeud(N_NON, avancer()->line); n->a = non_expr(); return n; }
    return comparaison();
}
static Node *addition(void);
static Node *comparaison(void) {
    Node *g = addition();
    for (;;) {
        int op = 0;
        if (mot("is") || sym("==")) op = OP_EQ;
        else if (sym("!=")) op = OP_NE;
        else if (sym("<")) op = OP_LT;
        else if (sym(">")) op = OP_GT;
        else if (sym("<=")) op = OP_LE;
        else if (sym(">=")) op = OP_GE;
        if (!op) return g;
        Node *n = noeud(N_BINAIRE, avancer()->line); n->op = op; n->a = g; n->b = addition(); g = n;
    }
}
static Node *multiplication(void);
static Node *addition(void) {
    Node *g = multiplication();
    while (sym("+") || sym("-")) {
        int op = sym("+") ? OP_ADD : OP_SUB;
        Node *n = noeud(N_BINAIRE, avancer()->line); n->op = op; n->a = g; n->b = multiplication(); g = n;
    }
    return g;
}
static Node *unaire(void);
static Node *multiplication(void) {
    Node *g = unaire();
    while (sym("*") || sym("/") || sym("%")) {
        int op = sym("*") ? OP_MUL : sym("/") ? OP_DIV : OP_MOD;
        Node *n = noeud(N_BINAIRE, avancer()->line); n->op = op; n->a = g; n->b = unaire(); g = n;
    }
    return g;
}
static Node *primaire(void);
static Node *suffixe(void) {
    Node *e = primaire();
    for (;;) {
        if (sym("(")) {
            Node *n = noeud(N_APPEL, avancer()->line); n->a = e;
            if (!sym(")")) {
                ajouter_fils(n, expression());
                while (sym(",")) { avancer(); ajouter_fils(n, expression()); }
            }
            attendre_sym(")");
            e = n;
        } else if (sym("[")) {
            Node *n = noeud(N_INDEX, avancer()->line); n->a = e; n->b = expression();
            attendre_sym("]");
            e = n;
        } else return e;
    }
}
static Node *unaire(void) {
    if (sym("-")) { Node *n = noeud(N_MOINS, avancer()->line); n->a = unaire(); return n; }
    return suffixe();
}
static Node *primaire(void) {
    Tok *t = cur();
    if (t->type == T_NUM) { avancer(); Node *n = noeud(N_NOMBRE, t->line); n->num = t->num; return n; }
    if (t->type == T_STR) { avancer(); Node *n = noeud(N_TEXTE, t->line); n->s = t->text; return n; }
    if (mot("true")) { avancer(); return noeud(N_VRAI, t->line); }
    if (mot("false")) { avancer(); return noeud(N_FAUX, t->line); }
    if (mot("nothing")) { avancer(); return noeud(N_RIEN, t->line); }
    if (t->type == T_NAME) { avancer(); Node *n = noeud(N_VAR, t->line); n->s = t->text; return n; }
    if (sym("(")) { avancer(); Node *e = expression(); attendre_sym(")"); return e; }
    if (sym("[")) {
        Node *n = noeud(N_LISTE, avancer()->line);
        if (!sym("]")) {
            ajouter_fils(n, expression());
            while (sym(",")) { avancer(); ajouter_fils(n, expression()); }
        }
        attendre_sym("]");
        return n;
    }
    if (t->type == T_EOF) err_incomplete = 1;
    erreur(t->line, "I don't understand '%s' here", decrire(t));
    return NULL;
}

static Node *programme(void) {
    Node *b = noeud(N_BLOC, 1);
    p = 0;
    sauter_lignes();
    while (cur()->type != T_EOF) { ajouter_fils(b, instruction()); sauter_lignes(); }
    return b;
}

/* ───────────── Valeurs ───────────── */
enum { V_RIEN, V_BOOL, V_NOMBRE, V_TEXTE, V_LISTE, V_FONCTION, V_NATIVE };
typedef struct Liste Liste;
typedef struct Fonction Fonction;
typedef struct { int t; double n; char *s; Liste *l; Fonction *f; int b; } Valeur;
struct Liste { Valeur *el; int n, cap; };
typedef struct Env Env;
struct Fonction { Node *decl; Env *env; };
struct Env { char **noms; Valeur *vals; int n, cap; Env *parent; };

static Valeur V_rien(void) { Valeur v = {0}; return v; }
static Valeur V_bool(int b) { Valeur v = {0}; v.t = V_BOOL; v.b = b ? 1 : 0; return v; }
static Valeur V_num(double n) { Valeur v = {0}; v.t = V_NOMBRE; v.n = n; return v; }
static Valeur V_txt(char *s) { Valeur v = {0}; v.t = V_TEXTE; v.s = s; return v; }
static Valeur V_lst(Liste *l) { Valeur v = {0}; v.t = V_LISTE; v.l = l; return v; }
static Liste *liste_nouvelle(void) { return xmalloc(sizeof(Liste)); }
static void liste_ajouter(Liste *l, Valeur x) {
    if (l->n == l->cap) { l->cap = l->cap ? l->cap * 2 : 8; l->el = xrealloc(l->el, sizeof(Valeur) * l->cap); }
    l->el[l->n++] = x;
}

static Valeur *env_chercher(Env *e, const char *nom) {
    for (; e; e = e->parent)
        for (int i = 0; i < e->n; i++) if (!strcmp(e->noms[i], nom)) return &e->vals[i];
    return NULL;
}
static void env_local(Env *e, const char *nom, Valeur v) {
    for (int i = 0; i < e->n; i++) if (!strcmp(e->noms[i], nom)) { e->vals[i] = v; return; }
    if (e->n == e->cap) {
        e->cap = e->cap ? e->cap * 2 : 8;
        e->noms = xrealloc(e->noms, sizeof(char *) * e->cap);
        e->vals = xrealloc(e->vals, sizeof(Valeur) * e->cap);
    }
    e->noms[e->n] = (char *)nom; e->vals[e->n] = v; e->n++;
}
static void env_mettre(Env *e, const char *nom, Valeur v) {
    Valeur *x = env_chercher(e, nom);
    if (x) *x = v; else env_local(e, nom, v);
}

static const char *nom_type(Valeur v) {
    switch (v.t) {
        case V_RIEN: return "nothing";
        case V_BOOL: return "boolean";
        case V_NOMBRE: return "number";
        case V_TEXTE: return "text";
        case V_LISTE: return "list";
        default: return "function";
    }
}

static char *format_nombre(double d) {
    char b[64];
    if (isnan(d)) return xstrdup("not a number");
    if (isinf(d)) return xstrdup(d > 0 ? "infinity" : "-infinity");
    if (d == floor(d) && fabs(d) < 1e15) snprintf(b, sizeof b, "%.0f", d == 0 ? 0.0 : d);
    else snprintf(b, sizeof b, "%.15g", d);
    return xstrdup(b);
}

static void en_texte_sb(SB *b, Valeur v, int guillemets) {
    switch (v.t) {
        case V_RIEN: sb_add(b, "nothing"); break;
        case V_BOOL: sb_add(b, v.b ? "true" : "false"); break;
        case V_NOMBRE: sb_add(b, format_nombre(v.n)); break;
        case V_TEXTE:
            if (guillemets) { sb_add(b, "\""); sb_add(b, v.s); sb_add(b, "\""); }
            else sb_add(b, v.s);
            break;
        case V_LISTE:
            sb_add(b, "[");
            for (int i = 0; i < v.l->n; i++) { if (i) sb_add(b, ", "); en_texte_sb(b, v.l->el[i], 1); }
            sb_add(b, "]");
            break;
        case V_FONCTION: sb_add(b, "<function "); sb_add(b, v.f->decl->s); sb_add(b, ">"); break;
        default: sb_add(b, "<built-in function>"); break;
    }
}
static char *en_texte(Valeur v) {
    if (v.t == V_TEXTE) return v.s;
    SB b = {0}; en_texte_sb(&b, v, 0); return sb_take(&b);
}

static int est_vrai(Valeur v) {
    switch (v.t) {
        case V_RIEN: return 0;
        case V_BOOL: return v.b;
        case V_NOMBRE: return v.n != 0;
        case V_TEXTE: return v.s[0] != 0;
        case V_LISTE: return v.l->n > 0;
        default: return 1;
    }
}

static int egal(Valeur a, Valeur b) {
    if (a.t != b.t) return 0;
    switch (a.t) {
        case V_RIEN: return 1;
        case V_BOOL: return a.b == b.b;
        case V_NOMBRE: return a.n == b.n;
        case V_TEXTE: return !strcmp(a.s, b.s);
        case V_LISTE:
            if (a.l == b.l) return 1;
            if (a.l->n != b.l->n) return 0;
            for (int i = 0; i < a.l->n; i++) if (!egal(a.l->el[i], b.l->el[i])) return 0;
            return 1;
        case V_FONCTION: return a.f == b.f;
        default: return a.b == b.b;
    }
}

static int texte_en_nombre(const char *s, double *out) {
    char tmp[128]; size_t n = strlen(s);
    if (n == 0 || n >= sizeof tmp) return 0;
    strcpy(tmp, s);
    for (char *c = tmp; *c; c++) if (*c == ',') *c = '.';
    char *deb = tmp; while (isspace((unsigned char)*deb)) deb++;
    if (!*deb) return 0;
    char *fin; double d = strtod(deb, &fin);
    while (isspace((unsigned char)*fin)) fin++;
    if (*fin) return 0;
    *out = d; return 1;
}

/* UTF-8 */
static int est_debut_car(unsigned char c) { return (c & 0xC0) != 0x80; }
static int utf8_longueur(const char *s) { int n = 0; for (; *s; s++) if (est_debut_car((unsigned char)*s)) n++; return n; }
static const char *utf8_aller(const char *s, int i) {
    int k = -1;
    for (; *s; s++) if (est_debut_car((unsigned char)*s) && ++k == i) return s;
    return NULL;
}
static int utf8_taille_car(const char *s) { int n = 1; while (s[n] && !est_debut_car((unsigned char)s[n])) n++; return n; }

/* ───────────── Games: window, shapes, keyboard, mouse ───────────── */
#ifndef _WIN32
typedef unsigned int COLORREF;
#define RGB(r, g, b) ((COLORREF)(((unsigned)(r)) | ((unsigned)(g) << 8) | ((unsigned)(b) << 16)))
#endif

static int g_open, g_closed, g_w, g_h, g_mx, g_my, g_click_frame;
#ifdef _WIN32
static int g_click;
#endif
static COLORREF g_bg = RGB(0, 0, 0);

static const struct { const char *nom; int r, g, b; } COULEURS[] = {
    {"black", 0, 0, 0}, {"white", 255, 255, 255}, {"red", 230, 40, 50}, {"green", 40, 180, 70},
    {"blue", 40, 100, 230}, {"yellow", 250, 220, 40}, {"orange", 255, 140, 20}, {"purple", 150, 60, 200},
    {"pink", 255, 120, 180}, {"gray", 128, 128, 128}, {"grey", 128, 128, 128}, {"navy", 15, 20, 60},
    {"sky", 120, 190, 255}, {"brown", 130, 80, 40}, {"lime", 150, 240, 60}, {"gold", 255, 200, 50},
    {"cyan", 40, 220, 230}, {"dark", 25, 25, 35}, {NULL, 0, 0, 0}
};

static COLORREF couleur(const char *s, int ligne) {
    if (s[0] == '#' && strlen(s) == 7) {
        unsigned v = (unsigned)strtoul(s + 1, NULL, 16);
        return RGB((v >> 16) & 255, (v >> 8) & 255, v & 255);
    }
    char low[32]; size_t i = 0;
    for (; s[i] && i < 31; i++) low[i] = (char)tolower((unsigned char)s[i]);
    low[i] = 0;
    for (int k = 0; COULEURS[k].nom; k++)
        if (!strcmp(COULEURS[k].nom, low)) return RGB(COULEURS[k].r, COULEURS[k].g, COULEURS[k].b);
    erreur(ligne, "unknown color '%s' (try red, blue, green, yellow, white, black, orange, pink, purple, gold, navy, sky, or \"#ff8800\")", s);
    return 0;
}

#ifdef _WIN32
static HWND g_hwnd;
static HDC g_mem;
static DWORD g_last;

static LRESULT CALLBACK gfx_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_CLOSE: g_closed = 1; DestroyWindow(h); return 0;
    case WM_DESTROY: g_closed = 1; return 0;
    case WM_MOUSEMOVE: g_mx = (short)LOWORD(l); g_my = (short)HIWORD(l); return 0;
    case WM_LBUTTONDOWN: g_click = 1; return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps);
        BitBlt(dc, 0, 0, g_w, g_h, g_mem, 0, 0, SRCCOPY);
        EndPaint(h, &ps);
        return 0;
    }
    }
    return DefWindowProcW(h, m, w, l);
}
static void gfx_pump(void) {
    MSG msg;
    while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
}
static void gfx_clear(COLORREF c) {
    HBRUSH b = CreateSolidBrush(c); RECT r = {0, 0, g_w, g_h};
    FillRect(g_mem, &r, b); DeleteObject(b);
}
static void gfx_window(int w, int h, const char *titre) {
    DWORD style = (WS_OVERLAPPEDWINDOW & ~WS_THICKFRAME & ~WS_MAXIMIZEBOX) | WS_VISIBLE;
    WNDCLASSW wc; memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = gfx_proc; wc.hInstance = GetModuleHandleW(NULL);
    wc.lpszClassName = L"LMCGameWindow"; wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    RegisterClassW(&wc);
    RECT r = {0, 0, w, h}; AdjustWindowRect(&r, style, FALSE);
    wchar_t wt[256]; MultiByteToWideChar(CP_UTF8, 0, titre, -1, wt, 256);
    g_hwnd = CreateWindowW(L"LMCGameWindow", wt, style, CW_USEDEFAULT, CW_USEDEFAULT,
                           r.right - r.left, r.bottom - r.top, NULL, NULL, wc.hInstance, NULL);
    HDC dc = GetDC(g_hwnd);
    g_mem = CreateCompatibleDC(dc);
    SelectObject(g_mem, CreateCompatibleBitmap(dc, w, h));
    ReleaseDC(g_hwnd, dc);
    g_w = w; g_h = h; g_open = 1; g_closed = 0;
    SetForegroundWindow(g_hwnd);
    gfx_clear(g_bg); gfx_pump();
    g_last = GetTickCount();
}
static void gfx_circle(int x, int y, int r, COLORREF c) {
    HBRUSH b = CreateSolidBrush(c);
    HGDIOBJ ob = SelectObject(g_mem, b), op = SelectObject(g_mem, GetStockObject(NULL_PEN));
    Ellipse(g_mem, x - r, y - r, x + r + 1, y + r + 1);
    SelectObject(g_mem, ob); SelectObject(g_mem, op); DeleteObject(b);
}
static void gfx_box(int x, int y, int w, int h, COLORREF c) {
    HBRUSH b = CreateSolidBrush(c); RECT r = {x, y, x + w, y + h};
    FillRect(g_mem, &r, b); DeleteObject(b);
}
static void gfx_line(int x1, int y1, int x2, int y2, COLORREF c, int t) {
    HPEN p = CreatePen(PS_SOLID, t, c); HGDIOBJ op = SelectObject(g_mem, p);
    MoveToEx(g_mem, x1, y1, NULL); LineTo(g_mem, x2, y2);
    SelectObject(g_mem, op); DeleteObject(p);
}
static void gfx_label(int x, int y, const char *s, COLORREF c, int size) {
    HFONT f = CreateFontW(-size, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Segoe UI");
    HGDIOBJ of = SelectObject(g_mem, f);
    SetBkMode(g_mem, TRANSPARENT); SetTextColor(g_mem, c);
    wchar_t ws[1024]; int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, ws, 1024);
    if (n > 0) TextOutW(g_mem, x, y, ws, n - 1);
    SelectObject(g_mem, of); DeleteObject(f);
}
static int gfx_show(void) {
    if (g_closed) return 0;
    InvalidateRect(g_hwnd, NULL, FALSE); UpdateWindow(g_hwnd);
    gfx_pump();
    DWORD now = GetTickCount(), el = now - g_last;
    if (el < 16) Sleep(16 - el);
    g_last = GetTickCount();
    gfx_pump();
    g_click_frame = g_click; g_click = 0;
    return !g_closed;
}
static int gfx_key(const char *nom, int ligne) {
    int vk = 0; char low[16]; size_t i = 0;
    for (; nom[i] && i < 15; i++) low[i] = (char)tolower((unsigned char)nom[i]);
    low[i] = 0;
    if (!strcmp(low, "left")) vk = VK_LEFT; else if (!strcmp(low, "right")) vk = VK_RIGHT;
    else if (!strcmp(low, "up")) vk = VK_UP; else if (!strcmp(low, "down")) vk = VK_DOWN;
    else if (!strcmp(low, "space")) vk = VK_SPACE; else if (!strcmp(low, "enter")) vk = VK_RETURN;
    else if (!strcmp(low, "escape")) vk = VK_ESCAPE; else if (!strcmp(low, "shift")) vk = VK_SHIFT;
    else if (strlen(low) == 1 && isalpha((unsigned char)low[0])) vk = toupper((unsigned char)low[0]);
    else if (strlen(low) == 1 && isdigit((unsigned char)low[0])) vk = low[0];
    else erreur(ligne, "unknown key '%s' (try \"left\", \"right\", \"up\", \"down\", \"space\", \"enter\", or a letter like \"a\")", nom);
    if (GetForegroundWindow() != g_hwnd) return 0;
    return (GetAsyncKeyState(vk) & 0x8000) != 0;
}
static void gfx_wait(double s) { DWORD end = GetTickCount() + (DWORD)(s * 1000); while (GetTickCount() < end && !g_closed) { gfx_pump(); Sleep(10); } }
static void gfx_finish(void) { if (g_open) while (gfx_show()) { } }

#elif defined(LMC_HEADLESS)
/* test build: no screen, runs a few frames */
static int g_frames;
static void gfx_window(int w, int h, const char *t) { (void)t; g_w = w; g_h = h; g_open = 1; const char *e = getenv("LMC_FRAMES"); g_frames = e ? atoi(e) : 3; printf("[window %dx%d]\n", w, h); }
static void gfx_clear(COLORREF c) { (void)c; }
static void gfx_circle(int x, int y, int r, COLORREF c) { (void)c; if (getenv("LMC_TRACE")) printf("[circle %d %d %d]\n", x, y, r); }
static void gfx_box(int x, int y, int w, int h, COLORREF c) { (void)c; if (getenv("LMC_TRACE")) printf("[box %d %d %d %d]\n", x, y, w, h); }
static void gfx_line(int a, int b, int c2, int d, COLORREF c, int t) { (void)a; (void)b; (void)c2; (void)d; (void)c; (void)t; }
static void gfx_label(int x, int y, const char *s, COLORREF c, int size) { (void)c; (void)size; if (getenv("LMC_TRACE")) printf("[label %d %d %s]\n", x, y, s); }
static int gfx_show(void) { if (g_frames-- <= 0) { g_closed = 1; return 0; } g_click_frame = 0; return 1; }
static int gfx_key(const char *nom, int ligne) { (void)ligne; const char *k = getenv("LMC_KEY"); return k && !strcmp(k, nom); }
static void gfx_wait(double s) { (void)s; }
static void gfx_finish(void) { }

#else
static void gfx_pas_dispo(void) { erreur(0, "games (window, circle, box...) need lmc.exe on Windows"); }
static void gfx_window(int w, int h, const char *t) { (void)w; (void)h; (void)t; gfx_pas_dispo(); }
static void gfx_clear(COLORREF c) { (void)c; gfx_pas_dispo(); }
static void gfx_circle(int x, int y, int r, COLORREF c) { (void)x; (void)y; (void)r; (void)c; gfx_pas_dispo(); }
static void gfx_box(int x, int y, int w, int h, COLORREF c) { (void)x; (void)y; (void)w; (void)h; (void)c; gfx_pas_dispo(); }
static void gfx_line(int a, int b, int c2, int d, COLORREF c, int t) { (void)a; (void)b; (void)c2; (void)d; (void)c; (void)t; gfx_pas_dispo(); }
static void gfx_label(int x, int y, const char *s, COLORREF c, int size) { (void)x; (void)y; (void)s; (void)c; (void)size; gfx_pas_dispo(); }
static int gfx_show(void) { gfx_pas_dispo(); return 0; }
static int gfx_key(const char *nom, int ligne) { (void)nom; (void)ligne; gfx_pas_dispo(); return 0; }
static void gfx_wait(double s) { (void)s; }
static void gfx_finish(void) { }
#endif

static void besoin_fenetre(int ligne) {
    if (!g_open) erreur(ligne, "open a window first, for example: window(800, 600, \"My game\")");
}

/* ───────────── Interpréteur ───────────── */
enum { ST_OK, ST_RETOUR, ST_ARRET, ST_CONTINUE };
static Valeur valeur_retour;
static int profondeur_appels;
static Env *globales;

static Valeur evaluer(Node *n, Env *e);
static int executer(Node *n, Env *e);
static Valeur appeler(Valeur f, Valeur *args, int nargs, int ligne);

static double nombre_de(Valeur v, int ligne) {
    if (v.t == V_NOMBRE) return v.n;
    if (v.t == V_BOOL) return v.b;
    if (v.t == V_TEXTE) { double d; if (texte_en_nombre(v.s, &d)) return d; }
    erreur(ligne, "'%s' n'est not a number", en_texte(v));
    return 0;
}

static int executer_bloc(Node *b, Env *e) {
    for (int i = 0; i < b->n; i++) {
        int s = executer(b->v[i], e);
        if (s != ST_OK) return s;
    }
    return ST_OK;
}

static int executer(Node *n, Env *e) {
    switch (n->k) {
    case N_AFFICHER: {
        for (int i = 0; i < n->n; i++) {
            if (i) fputs(" ", stdout);
            fputs(en_texte(evaluer(n->v[i], e)), stdout);
        }
        fputs("\n", stdout); fflush(stdout);
        return ST_OK;
    }
    case N_DEMANDER: {
        if (n->a) { fputs(en_texte(evaluer(n->a, e)), stdout); fputs(" ", stdout); }
        fflush(stdout);
        char *r = lire_ligne();
        if (!r) r = xstrdup("");
        double d;
        env_mettre(e, n->s, texte_en_nombre(r, &d) ? V_num(d) : V_txt(r));
        return ST_OK;
    }
    case N_AFFECTER: env_mettre(e, n->s, evaluer(n->a, e)); return ST_OK;
    case N_AFFECTER_INDEX: {
        Valeur c = evaluer(n->a, e), i = evaluer(n->b, e), v = evaluer(n->c, e);
        if (c.t != V_LISTE) erreur(n->line, "you can only change an item of a list");
        int k = (int)nombre_de(i, n->line);
        if (k < 0) k += c.l->n;
        if (k < 0 || k >= c.l->n) erreur(n->line, "item %s does not exist (the list has %d items)", en_texte(i), c.l->n);
        c.l->el[k] = v;
        return ST_OK;
    }
    case N_SI:
        if (est_vrai(evaluer(n->a, e))) return executer_bloc(n->b, e);
        if (n->c) return executer_bloc(n->c, e);
        return ST_OK;
    case N_TANTQUE:
        while (est_vrai(evaluer(n->a, e))) {
            int s = executer_bloc(n->b, e);
            if (s == ST_ARRET) break;
            if (s == ST_RETOUR) return s;
        }
        return ST_OK;
    case N_IMAGE: {
        besoin_fenetre(n->line);
        while (!g_closed) {
            gfx_clear(g_bg);
            int s = executer_bloc(n->b, e);
            if (s == ST_ARRET) break;
            if (s == ST_RETOUR) return s;
            if (!gfx_show()) break;
        }
        return ST_OK;
    }
    case N_REPETER: {
        long fois = (long)nombre_de(evaluer(n->a, e), n->line);
        for (long i = 0; i < fois; i++) {
            int s = executer_bloc(n->b, e);
            if (s == ST_ARRET) break;
            if (s == ST_RETOUR) return s;
        }
        return ST_OK;
    }
    case N_POUR: {
        double deb = nombre_de(evaluer(n->a, e), n->line);
        double fin = nombre_de(evaluer(n->b, e), n->line);
        double pas = n->c ? nombre_de(evaluer(n->c, e), n->line) : (fin >= deb ? 1 : -1);
        if (pas == 0) erreur(n->line, "step cannot be 0");
        for (double i = deb; pas > 0 ? i <= fin : i >= fin; i += pas) {
            env_mettre(e, n->s, V_num(i));
            int s = executer_bloc(n->d, e);
            if (s == ST_ARRET) break;
            if (s == ST_RETOUR) return s;
        }
        return ST_OK;
    }
    case N_POURCHAQUE: {
        Valeur c = evaluer(n->a, e);
        if (c.t == V_LISTE) {
            int taille = c.l->n;
            Valeur *copie = xmalloc(sizeof(Valeur) * (taille + 1));
            memcpy(copie, c.l->el, sizeof(Valeur) * taille);
            for (int i = 0; i < taille; i++) {
                env_mettre(e, n->s, copie[i]);
                int s = executer_bloc(n->b, e);
                if (s == ST_ARRET) break;
                if (s == ST_RETOUR) { free(copie); return s; }
            }
            free(copie);
        } else if (c.t == V_TEXTE) {
            const char *t = c.s;
            while (*t) {
                int k = utf8_taille_car(t);
                env_mettre(e, n->s, V_txt(xstrndup(t, k)));
                t += k;
                int s = executer_bloc(n->b, e);
                if (s == ST_ARRET) break;
                if (s == ST_RETOUR) return s;
            }
        } else erreur(n->line, "'for each' needs a list or a text");
        return ST_OK;
    }
    case N_FONCTION: {
        Fonction *f = xmalloc(sizeof *f); f->decl = n; f->env = e;
        Valeur v = {0}; v.t = V_FONCTION; v.f = f;
        env_mettre(e, n->s, v);
        return ST_OK;
    }
    case N_RETOURNER: valeur_retour = n->a ? evaluer(n->a, e) : V_rien(); return ST_RETOUR;
    case N_ARRETER: return ST_ARRET;
    case N_CONTINUER: return ST_CONTINUE;
    case N_EXPR: evaluer(n->a, e); return ST_OK;
    case N_BLOC: return executer_bloc(n, e);
    }
    return ST_OK;
}

static const char *nom_op(int op) {
    static const char *noms[] = {"", "+", "-", "*", "/", "%", "==", "!=", "<", ">", "<=", ">="};
    return noms[op];
}

static Valeur operation(int op, Valeur a, Valeur b, int ligne) {
    if (op == OP_EQ) return V_bool(egal(a, b));
    if (op == OP_NE) return V_bool(!egal(a, b));
    if (op == OP_ADD && (a.t == V_TEXTE || b.t == V_TEXTE)) {
        SB s = {0}; sb_add(&s, en_texte(a)); sb_add(&s, en_texte(b)); return V_txt(sb_take(&s));
    }
    if (op == OP_ADD && a.t == V_LISTE && b.t == V_LISTE) {
        Liste *l = liste_nouvelle();
        for (int i = 0; i < a.l->n; i++) liste_ajouter(l, a.l->el[i]);
        for (int i = 0; i < b.l->n; i++) liste_ajouter(l, b.l->el[i]);
        return V_lst(l);
    }
    if (op >= OP_LT && a.t == V_TEXTE && b.t == V_TEXTE) {
        int c = strcmp(a.s, b.s);
        return V_bool(op == OP_LT ? c < 0 : op == OP_GT ? c > 0 : op == OP_LE ? c <= 0 : c >= 0);
    }
    if (a.t != V_NOMBRE || b.t != V_NOMBRE)
        erreur(ligne, "cannot do '%s' between %s and %s", nom_op(op), nom_type(a), nom_type(b));
    double x = a.n, y = b.n;
    switch (op) {
        case OP_ADD: return V_num(x + y);
        case OP_SUB: return V_num(x - y);
        case OP_MUL: return V_num(x * y);
        case OP_DIV: if (y == 0) erreur(ligne, "division by zero"); return V_num(x / y);
        case OP_MOD: {
            if (y == 0) erreur(ligne, "division by zero");
            double r = fmod(x, y);
            if (r != 0 && ((r < 0) != (y < 0))) r += y;
            return V_num(r);
        }
        case OP_LT: return V_bool(x < y);
        case OP_GT: return V_bool(x > y);
        case OP_LE: return V_bool(x <= y);
        case OP_GE: return V_bool(x >= y);
    }
    return V_rien();
}

static Valeur evaluer(Node *n, Env *e) {
    switch (n->k) {
    case N_NOMBRE: return V_num(n->num);
    case N_TEXTE: return V_txt(n->s);
    case N_VRAI: return V_bool(1);
    case N_FAUX: return V_bool(0);
    case N_RIEN: return V_rien();
    case N_VAR: {
        Valeur *v = env_chercher(e, n->s);
        if (!v) erreur(n->line, "variable '%s' does not exist", n->s);
        return *v;
    }
    case N_LISTE: {
        Liste *l = liste_nouvelle();
        for (int i = 0; i < n->n; i++) liste_ajouter(l, evaluer(n->v[i], e));
        return V_lst(l);
    }
    case N_MOINS: return V_num(-nombre_de(evaluer(n->a, e), n->line));
    case N_NON: return V_bool(!est_vrai(evaluer(n->a, e)));
    case N_ET: { Valeur g = evaluer(n->a, e); return est_vrai(g) ? evaluer(n->b, e) : g; }
    case N_OU: { Valeur g = evaluer(n->a, e); return est_vrai(g) ? g : evaluer(n->b, e); }
    case N_BINAIRE: {
        Valeur a = evaluer(n->a, e), b = evaluer(n->b, e);
        return operation(n->op, a, b, n->line);
    }
    case N_INDEX: {
        Valeur c = evaluer(n->a, e), i = evaluer(n->b, e);
        if (c.t == V_LISTE) {
            int k = (int)nombre_de(i, n->line);
            if (k < 0) k += c.l->n;
            if (k < 0 || k >= c.l->n) erreur(n->line, "item %s does not exist (the list has %d items)", en_texte(i), c.l->n);
            return c.l->el[k];
        }
        if (c.t == V_TEXTE) {
            int k = (int)nombre_de(i, n->line), lg = utf8_longueur(c.s);
            if (k < 0) k += lg;
            const char *q = (k >= 0 && k < lg) ? utf8_aller(c.s, k) : NULL;
            if (!q) erreur(n->line, "letter %s does not exist (the text has %d letters)", en_texte(i), lg);
            return V_txt(xstrndup(q, utf8_taille_car(q)));
        }
        erreur(n->line, "[ ] only works on a list or a text");
    }
    case N_APPEL: {
        Valeur f = evaluer(n->a, e);
        Valeur *args = xmalloc(sizeof(Valeur) * (n->n + 1));
        for (int i = 0; i < n->n; i++) args[i] = evaluer(n->v[i], e);
        Valeur r = appeler(f, args, n->n, n->line);
        free(args);
        return r;
    }
    }
    erreur(n->line, "unknown instruction");
    return V_rien();
}

/* ───────────── Fonctions intégrées ───────────── */
static const char *NATIVES[] = {
    "length", "text", "number", "add", "remove", "random", "round", "sqrt",
    "abs", "max", "min", "sum", "upper", "lower", "split", "join",
    "contains", "reverse", "sort", "type",
    "window", "background", "clear", "circle", "box", "line", "label", "show",
    "key", "mouse_x", "mouse_y", "clicked", "distance", "wait", "width", "height", "touching", NULL
};

static void nb_args(const char *nom, int n, int mini, int maxi, int ligne) {
    if (n < mini || n > maxi) {
        if (mini == maxi) erreur(ligne, "'%s' expects %d argument(s), got %d", nom, mini, n);
        erreur(ligne, "'%s' expects between %d and %d arguments, got %d", nom, mini, maxi, n);
    }
}
static Liste *liste_arg(const char *nom, Valeur v, int ligne) {
    if (v.t != V_LISTE) erreur(ligne, "'%s' needs a list", nom);
    return v.l;
}
static char *texte_arg(const char *nom, Valeur v, int ligne) {
    if (v.t != V_TEXTE) erreur(ligne, "'%s' needs a text", nom);
    return v.s;
}
static int cmp_valeurs(const void *pa, const void *pb) {
    const Valeur *a = pa, *b = pb;
    if (a->t == V_NOMBRE) return (a->n > b->n) - (a->n < b->n);
    return strcmp(a->s, b->s);
}
static char *changer_casse(const char *s, int maj) {
    char *r = xstrdup(s);
    for (unsigned char *c = (unsigned char *)r; *c; c++) {
        if (*c < 0x80) *c = (unsigned char)(maj ? toupper(*c) : tolower(*c));
        else if (*c == 0xC3 && c[1]) {
            unsigned char d = c[1];
            if (maj && d >= 0xA0 && d <= 0xBE && d != 0xB7) c[1] = d - 0x20;
            if (!maj && d >= 0x80 && d <= 0x9E && d != 0x97) c[1] = d + 0x20;
            c++;
        }
    }
    return r;
}

static Valeur native(int id, Valeur *a, int n, int l) {
    const char *nom = NATIVES[id];
    switch (id) {
    case 0: /* longueur */
        nb_args(nom, n, 1, 1, l);
        if (a[0].t == V_LISTE) return V_num(a[0].l->n);
        if (a[0].t == V_TEXTE) return V_num(utf8_longueur(a[0].s));
        erreur(l, "'longueur' needs a list or a text");
    case 1: nb_args(nom, n, 1, 1, l); return V_txt(en_texte(a[0]));
    case 2: nb_args(nom, n, 1, 1, l); return V_num(nombre_de(a[0], l));
    case 3: nb_args(nom, n, 2, 2, l); liste_ajouter(liste_arg(nom, a[0], l), a[1]); return a[0];
    case 4: { /* retirer */
        nb_args(nom, n, 1, 2, l);
        Liste *li = liste_arg(nom, a[0], l);
        if (li->n == 0) erreur(l, "the list is empty");
        int k = n == 2 ? (int)nombre_de(a[1], l) : li->n - 1;
        if (k < 0) k += li->n;
        if (k < 0 || k >= li->n) erreur(l, "item %d does not exist", k);
        Valeur x = li->el[k];
        memmove(li->el + k, li->el + k + 1, sizeof(Valeur) * (li->n - k - 1));
        li->n--;
        return x;
    }
    case 5: { /* aléatoire */
        nb_args(nom, n, 2, 2, l);
        long x = (long)nombre_de(a[0], l), y = (long)nombre_de(a[1], l);
        if (y < x) { long t = x; x = y; y = t; }
        return V_num(x + (long)((double)rand() / ((double)RAND_MAX + 1) * (y - x + 1)));
    }
    case 6: { /* arrondir */
        nb_args(nom, n, 1, 2, l);
        double x = nombre_de(a[0], l), f = pow(10, n == 2 ? nombre_de(a[1], l) : 0);
        return V_num(round(x * f) / f);
    }
    case 7: {
        nb_args(nom, n, 1, 1, l);
        double x = nombre_de(a[0], l);
        if (x < 0) erreur(l, "no square root of a negative number");
        return V_num(sqrt(x));
    }
    case 8: nb_args(nom, n, 1, 1, l); return V_num(fabs(nombre_de(a[0], l)));
    case 9: case 10: case 11: { /* max, min, somme */
        Valeur *el = a; int m = n;
        if (n == 1 && a[0].t == V_LISTE) { el = a[0].l->el; m = a[0].l->n; }
        if (id == 11) { double s = 0; for (int i = 0; i < m; i++) s += nombre_de(el[i], l); return V_num(s); }
        if (m == 0) erreur(l, "'%s' needs at least one value", nom);
        double best = nombre_de(el[0], l);
        for (int i = 1; i < m; i++) { double x = nombre_de(el[i], l); if (id == 9 ? x > best : x < best) best = x; }
        return V_num(best);
    }
    case 12: nb_args(nom, n, 1, 1, l); return V_txt(changer_casse(texte_arg(nom, a[0], l), 1));
    case 13: nb_args(nom, n, 1, 1, l); return V_txt(changer_casse(texte_arg(nom, a[0], l), 0));
    case 14: { /* découper */
        nb_args(nom, n, 1, 2, l);
        const char *s = texte_arg(nom, a[0], l);
        const char *sep = n == 2 ? texte_arg(nom, a[1], l) : " ";
        Liste *li = liste_nouvelle();
        if (!*sep) {
            while (*s) { int k = utf8_taille_car(s); liste_ajouter(li, V_txt(xstrndup(s, k))); s += k; }
            return V_lst(li);
        }
        size_t ls = strlen(sep);
        for (;;) {
            const char *q = strstr(s, sep);
            size_t k = q ? (size_t)(q - s) : strlen(s);
            if (k > 0 || n == 2) liste_ajouter(li, V_txt(xstrndup(s, k)));
            if (!q) break;
            s = q + ls;
        }
        return V_lst(li);
    }
    case 15: { /* joindre */
        nb_args(nom, n, 1, 2, l);
        Liste *li = liste_arg(nom, a[0], l);
        const char *sep = n == 2 ? texte_arg(nom, a[1], l) : "";
        SB b = {0}; sb_add(&b, "");
        for (int i = 0; i < li->n; i++) { if (i) sb_add(&b, sep); sb_add(&b, en_texte(li->el[i])); }
        return V_txt(sb_take(&b));
    }
    case 16: /* contient */
        nb_args(nom, n, 2, 2, l);
        if (a[0].t == V_LISTE) { for (int i = 0; i < a[0].l->n; i++) if (egal(a[0].l->el[i], a[1])) return V_bool(1); return V_bool(0); }
        if (a[0].t == V_TEXTE) return V_bool(strstr(a[0].s, en_texte(a[1])) != NULL);
        erreur(l, "'contient' needs a list or a text");
    case 17: /* inverser */
        nb_args(nom, n, 1, 1, l);
        if (a[0].t == V_LISTE) {
            Liste *li = liste_nouvelle();
            for (int i = a[0].l->n - 1; i >= 0; i--) liste_ajouter(li, a[0].l->el[i]);
            return V_lst(li);
        }
        if (a[0].t == V_TEXTE) {
            size_t len = strlen(a[0].s); char *r = xmalloc(len + 1); const char *s = a[0].s; size_t pos = len;
            while (*s) { int k = utf8_taille_car(s); pos -= k; memcpy(r + pos, s, k); s += k; }
            return V_txt(r);
        }
        erreur(l, "'inverser' needs a list or a text");
    case 18: { /* trier */
        nb_args(nom, n, 1, 1, l);
        Liste *src = liste_arg(nom, a[0], l), *li = liste_nouvelle();
        for (int i = 0; i < src->n; i++) {
            if (src->el[i].t != V_NOMBRE && src->el[i].t != V_TEXTE) erreur(l, "'trier' works on numbers or texts");
            if (src->el[i].t != src->el[0].t) erreur(l, "'trier' cannot mix numbers and texts");
            liste_ajouter(li, src->el[i]);
        }
        if (li->n) qsort(li->el, li->n, sizeof(Valeur), cmp_valeurs);
        return V_lst(li);
    }
    case 19: nb_args(nom, n, 1, 1, l); return V_txt((char *)nom_type(a[0]));
    /* ── games ── */
    case 20: { /* window(width, height, title) */
        nb_args(nom, n, 2, 3, l);
        if (g_open) erreur(l, "the window is already open");
        int w = (int)nombre_de(a[0], l), h = (int)nombre_de(a[1], l);
        if (w < 100 || h < 100 || w > 4000 || h > 4000) erreur(l, "window size must be between 100 and 4000");
        gfx_window(w, h, n == 3 ? en_texte(a[2]) : "LMC game");
        return V_rien();
    }
    case 21: nb_args(nom, n, 1, 1, l); g_bg = couleur(texte_arg(nom, a[0], l), l); return V_rien();
    case 22: nb_args(nom, n, 0, 1, l); besoin_fenetre(l); gfx_clear(n ? couleur(texte_arg(nom, a[0], l), l) : g_bg); return V_rien();
    case 23: /* circle(x, y, radius, color) */
        nb_args(nom, n, 3, 4, l); besoin_fenetre(l);
        gfx_circle((int)nombre_de(a[0], l), (int)nombre_de(a[1], l), (int)nombre_de(a[2], l), n == 4 ? couleur(texte_arg(nom, a[3], l), l) : RGB(255, 255, 255));
        return V_rien();
    case 24: /* box(x, y, width, height, color) */
        nb_args(nom, n, 4, 5, l); besoin_fenetre(l);
        gfx_box((int)nombre_de(a[0], l), (int)nombre_de(a[1], l), (int)nombre_de(a[2], l), (int)nombre_de(a[3], l), n == 5 ? couleur(texte_arg(nom, a[4], l), l) : RGB(255, 255, 255));
        return V_rien();
    case 25: /* line(x1, y1, x2, y2, color, thickness) */
        nb_args(nom, n, 4, 6, l); besoin_fenetre(l);
        gfx_line((int)nombre_de(a[0], l), (int)nombre_de(a[1], l), (int)nombre_de(a[2], l), (int)nombre_de(a[3], l),
                 n >= 5 ? couleur(texte_arg(nom, a[4], l), l) : RGB(255, 255, 255), n == 6 ? (int)nombre_de(a[5], l) : 3);
        return V_rien();
    case 26: /* label(x, y, text, color, size) */
        nb_args(nom, n, 3, 5, l); besoin_fenetre(l);
        gfx_label((int)nombre_de(a[0], l), (int)nombre_de(a[1], l), en_texte(a[2]),
                  n >= 4 ? couleur(texte_arg(nom, a[3], l), l) : RGB(255, 255, 255), n == 5 ? (int)nombre_de(a[4], l) : 28);
        return V_rien();
    case 27: nb_args(nom, n, 0, 0, l); besoin_fenetre(l); return V_bool(gfx_show());
    case 28: nb_args(nom, n, 1, 1, l); besoin_fenetre(l); return V_bool(gfx_key(texte_arg(nom, a[0], l), l));
    case 29: nb_args(nom, n, 0, 0, l); return V_num(g_mx);
    case 30: nb_args(nom, n, 0, 0, l); return V_num(g_my);
    case 31: nb_args(nom, n, 0, 0, l); return V_bool(g_click_frame);
    case 32: { /* distance(x1, y1, x2, y2) */
        nb_args(nom, n, 4, 4, l);
        double dx = nombre_de(a[0], l) - nombre_de(a[2], l), dy = nombre_de(a[1], l) - nombre_de(a[3], l);
        return V_num(sqrt(dx * dx + dy * dy));
    }
    case 33: nb_args(nom, n, 1, 1, l); gfx_wait(nombre_de(a[0], l)); return V_rien();
    case 34: nb_args(nom, n, 0, 0, l); return V_num(g_w);
    case 35: nb_args(nom, n, 0, 0, l); return V_num(g_h);
    case 36: { /* touching(x1, y1, r1, x2, y2, r2): do two circles touch? */
        nb_args(nom, n, 6, 6, l);
        double dx = nombre_de(a[0], l) - nombre_de(a[3], l), dy = nombre_de(a[1], l) - nombre_de(a[4], l);
        return V_bool(sqrt(dx * dx + dy * dy) < nombre_de(a[2], l) + nombre_de(a[5], l));
    }
    }
    return V_rien();
}

static Valeur appeler(Valeur f, Valeur *args, int nargs, int ligne) {
    if (f.t == V_NATIVE) return native(f.b, args, nargs, ligne);
    if (f.t != V_FONCTION) erreur(ligne, "%s is not a function", en_texte(f));
    Node *d = f.f->decl;
    if (nargs != d->nn) erreur(ligne, "'%s' expects %d argument(s), got %d", d->s, d->nn, nargs);
    if (++profondeur_appels > 3000) erreur(ligne, "too many nested function calls (endless recursion?)");
    Env *e = xmalloc(sizeof *e); e->parent = f.f->env;
    for (int i = 0; i < nargs; i++) env_local(e, d->noms[i], args[i]);
    int s = executer_bloc(d->a, e);
    profondeur_appels--;
    if (s == ST_RETOUR) { Valeur r = valeur_retour; valeur_retour = V_rien(); return r; }
    return V_rien();
}

static void initialiser(void) {
    globales = xmalloc(sizeof(Env));
    for (int i = 0; NATIVES[i]; i++) { Valeur v = {0}; v.t = V_NATIVE; v.b = i; env_local(globales, NATIVES[i], v); }
}

/* ───────────── Programme principal ───────────── */
static void pause_si_double_clic(void) {
#ifdef _WIN32
    DWORD liste[4];
    if (GetConsoleProcessList(liste, 4) <= 1) {
        fputs("\nPress Enter to close...", stdout); fflush(stdout);
        lire_ligne();
    }
#endif
}

static SB tampon;

static void mode_interactif(void) {
    printf("LMC %s - type your code and press Enter.\n", VERSION);
    printf("Example:  print \"Hello\"      To exit: quit\n\n");
    for (;;) {
        fputs(tampon.n ? "... " : ">>> ", stdout); fflush(stdout);
        char *ligne = lire_ligne();
        if (!ligne) break;
        if (!tampon.n) {
            char *t = ligne; while (isspace((unsigned char)*t)) t++;
            if (!strncmp(t, "quit", 4)) break;
        }
        sb_add(&tampon, ligne); sb_add(&tampon, "\n");
        if (setjmp(err_jmp) == 0) {
            err_incomplete = 0;
            decouper(tampon.s);
            Node *prog = programme();
            tampon.n = 0; tampon.s[0] = 0;
            for (int i = 0; i < prog->n; i++) {
                Node *ins = prog->v[i];
                if (ins->k == N_EXPR) {
                    Valeur v = evaluer(ins->a, globales);
                    if (v.t != V_RIEN && v.t != V_FONCTION) { SB b = {0}; en_texte_sb(&b, v, 1); puts(b.s); }
                } else executer(ins, globales);
            }
        } else {
            profondeur_appels = 0;
            if (err_incomplete && tampon.n) continue; /* bloc pas fini : on attend la suite */
            puts(err_msg);
            tampon.n = 0; if (tampon.s) tampon.s[0] = 0;
        }
    }
}

int main(int argc, char **argv) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
#endif
    srand((unsigned)time(NULL));
    initialiser();

    if (argc < 2) { mode_interactif(); return 0; }
    if (!strcmp(argv[1], "--version") || !strcmp(argv[1], "-v")) { printf("LMC %s\n", VERSION); return 0; }

    FILE *f = fopen(argv[1], "rb");
    if (!f) { printf("File not found: %s\n", argv[1]); pause_si_double_clic(); return 1; }
    SB src = {0}; char buf[4096]; size_t k;
    while ((k = fread(buf, 1, sizeof buf, f)) > 0) sb_addn(&src, buf, k);
    fclose(f);
    if (!src.s) sb_add(&src, "");

    if (setjmp(err_jmp)) {
        fflush(stdout);
        puts(err_msg);
        pause_si_double_clic();
        return 1;
    }
    decouper(src.s);
    Node *prog = programme();
    executer_bloc(prog, globales);
    fflush(stdout);
    gfx_finish();
    pause_si_double_clic();
    return 0;
}
