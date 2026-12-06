#!/usr/bin/env python3
"""
LMC - un langage de programmation simple, écrit en français.
Usage :
    python lmc.py fichier.sim   # exécuter un programme
    python lmc.py               # mode interactif
"""
import sys

VERSION = "1.0.0"

MOTS_CLES = {
    "print", "ask", "if", "then", "else", "end", "while",
    "do", "for", "each", "in", "from", "to", "step", "function",
    "return", "and", "or", "not", "true", "false", "nothing", "stop",
    "continue", "is", "write", "repeat", "times", "every", "frame",
}


class ErreurLMC(Exception):
    def __init__(self, message, ligne=None):
        self.ligne = ligne
        super().__init__(f"Error line {ligne}: {message}" if ligne else f"Error: {message}")


# ───────────────────────── Lexer ─────────────────────────
class Jeton:
    def __init__(self, type_, valeur, ligne):
        self.type, self.valeur, self.ligne = type_, valeur, ligne

    def __repr__(self):
        return f"Jeton({self.type}, {self.valeur!r}, l{self.ligne})"


SYMBOLES = ["==", "!=", "<=", ">=", "+", "-", "*", "/", "%", "<", ">", "=",
            "(", ")", "[", "]", ",", "{", "}", ":"]


def decouper(code):
    jetons, i, ligne, profondeur = [], 0, 1, 0
    while i < len(code):
        c = code[i]
        if c == "\n":
            if profondeur == 0:
                jetons.append(Jeton("NL", None, ligne))
            ligne += 1
            i += 1
        elif c in " \t\r":
            i += 1
        elif c == "#":
            while i < len(code) and code[i] != "\n":
                i += 1
        elif c.isdigit():
            debut = i
            while i < len(code) and (code[i].isdigit() or code[i] == "."):
                i += 1
            texte = code[debut:i]
            jetons.append(Jeton("NOMBRE", float(texte) if "." in texte else int(texte), ligne))
        elif c in "\"'":
            fin_car, i, morceaux = c, i + 1, []
            while i < len(code) and code[i] != fin_car:
                if code[i] == "\\" and i + 1 < len(code):
                    i += 1
                    morceaux.append({"n": "\n", "t": "\t"}.get(code[i], code[i]))
                else:
                    if code[i] == "\n":
                        ligne += 1
                    morceaux.append(code[i])
                i += 1
            if i >= len(code):
                raise ErreurLMC("unclosed text (a quote is missing)", ligne)
            i += 1
            jetons.append(Jeton("TEXTE", "".join(morceaux), ligne))
        elif c.isalpha() or c == "_":
            debut = i
            while i < len(code) and (code[i].isalnum() or code[i] == "_"):
                i += 1
            mot = code[debut:i]
            jetons.append(Jeton("MOT_CLE" if mot in MOTS_CLES else "NOM", mot, ligne))
        else:
            for s in SYMBOLES:
                if code.startswith(s, i):
                    if s in "([{":
                        profondeur += 1
                    elif s in ")]}":
                        profondeur = max(0, profondeur - 1)
                    jetons.append(Jeton("SYM", s, ligne))
                    i += len(s)
                    break
            else:
                raise ErreurLMC(f"unknown character '{c}'", ligne)
    jetons.append(Jeton("NL", None, ligne))
    jetons.append(Jeton("FIN_FICHIER", None, ligne))
    return jetons


# ───────────────────────── Parser ─────────────────────────
class Analyseur:
    def __init__(self, jetons):
        self.j, self.p = jetons, 0

    def courant(self):
        return self.j[self.p]

    def est(self, type_, valeur=None):
        t = self.courant()
        return t.type == type_ and (valeur is None or t.valeur == valeur)

    def mot(self, valeur):
        return self.est("MOT_CLE", valeur)

    def sym(self, valeur):
        return self.est("SYM", valeur)

    def avancer(self):
        t = self.j[self.p]
        self.p += 1
        return t

    def attendre(self, type_, valeur=None):
        if not self.est(type_, valeur):
            t = self.courant()
            attendu = valeur or type_.lower()
            trouve = t.valeur if t.valeur is not None else "end of line"
            raise ErreurLMC(f"expected '{attendu}' but found '{trouve}'", t.ligne)
        return self.avancer()

    def sauter_lignes(self):
        while self.est("NL"):
            self.avancer()

    def programme(self):
        instrs = []
        self.sauter_lignes()
        while not self.est("FIN_FICHIER"):
            instrs.append(self.instruction())
            self.sauter_lignes()
        return instrs

    def bloc(self, *fins):
        instrs = []
        self.sauter_lignes()
        while not any(self.mot(f) for f in fins):
            if self.est("FIN_FICHIER"):
                raise ErreurLMC(f"missing '{fins[0]}' to close the block", self.courant().ligne)
            instrs.append(self.instruction())
            self.sauter_lignes()
        return instrs

    def instruction(self):
        t = self.courant()
        l = t.ligne
        if self.mot("repeat"):
            self.avancer()
            nb = self.expression()
            self.attendre("MOT_CLE", "times")
            corps = self.bloc("end")
            self.avancer()
            return ("repeter", l, nb, corps)
        if self.mot("print") or self.mot("write"):
            self.avancer()
            vals = [self.expression()]
            while self.sym(","):
                self.avancer()
                vals.append(self.expression())
            return ("print", l, vals)
        if self.mot("ask"):
            self.avancer()
            nom = self.attendre("NOM").valeur
            question = None
            if not self.est("NL"):
                question = self.expression()
            return ("ask", l, nom, question)
        if self.mot("if"):
            return self.instr_si()
        if self.mot("every"):
            raise ErreurLMC("games (every frame, window, circle...) need lmc.exe on Windows", l)
        if self.mot("while"):
            self.avancer()
            cond = self.expression()
            self.attendre("MOT_CLE", "do")
            corps = self.bloc("end")
            self.avancer()
            return ("tant_que", l, cond, corps)
        if self.mot("for"):
            self.avancer()
            if self.mot("each"):
                self.avancer()
                var = self.attendre("NOM").valeur
                self.attendre("MOT_CLE", "in")
                liste = self.expression()
                self.attendre("MOT_CLE", "do")
                corps = self.bloc("end")
                self.avancer()
                return ("pour_chaque", l, var, liste, corps)
            var = self.attendre("NOM").valeur
            self.attendre("MOT_CLE", "from")
            debut = self.expression()
            self.attendre("MOT_CLE", "to")
            fin = self.expression()
            pas = None
            if self.mot("step"):
                self.avancer()
                pas = self.expression()
            self.attendre("MOT_CLE", "do")
            corps = self.bloc("end")
            self.avancer()
            return ("for", l, var, debut, fin, pas, corps)
        if self.mot("function"):
            self.avancer()
            nom = self.attendre("NOM").valeur
            self.attendre("SYM", "(")
            params = []
            if not self.sym(")"):
                params.append(self.attendre("NOM").valeur)
                while self.sym(","):
                    self.avancer()
                    params.append(self.attendre("NOM").valeur)
            self.attendre("SYM", ")")
            corps = self.bloc("end")
            self.avancer()
            return ("function", l, nom, params, corps)
        if self.mot("return"):
            self.avancer()
            val = None if self.est("NL") else self.expression()
            return ("return", l, val)
        if self.mot("stop"):
            self.avancer()
            return ("arreter", l)
        if self.mot("continue"):
            self.avancer()
            return ("continue", l)
        expr = self.expression()
        if self.sym("="):
            self.avancer()
            valeur = self.expression()
            if expr[0] == "var":
                return ("affecter", l, expr[2], valeur)
            if expr[0] == "index":
                return ("affecter_index", l, expr[2], expr[3], valeur)
            raise ErreurLMC("you can only assign to a variable or a list item", l)
        return ("expr", l, expr)

    def instr_si(self):
        l = self.avancer().ligne
        cond = self.expression()
        self.attendre("MOT_CLE", "then")
        alors = self.bloc("end", "else")
        sinon = []
        if self.mot("else"):
            self.avancer()
            if self.mot("if"):
                sinon = [self.instr_si()]
                return ("if", l, cond, alors, sinon)
            sinon = self.bloc("end")
        self.attendre("MOT_CLE", "end")
        return ("if", l, cond, alors, sinon)

    # Expressions (de la priorité la plus faible à la plus forte)
    def expression(self):
        return self.ou()

    def ou(self):
        g = self.et()
        while self.mot("or"):
            l = self.avancer().ligne
            g = ("binaire", l, "or", g, self.et())
        return g

    def et(self):
        g = self.non()
        while self.mot("and"):
            l = self.avancer().ligne
            g = ("binaire", l, "and", g, self.non())
        return g

    def non(self):
        if self.mot("not"):
            l = self.avancer().ligne
            return ("unaire", l, "not", self.non())
        return self.comparaison()

    def comparaison(self):
        g = self.addition()
        while self.est("SYM") and self.courant().valeur in ("==", "!=", "<", ">", "<=", ">=") or self.mot("is"):
            t = self.avancer()
            op = "==" if t.valeur == "is" else t.valeur
            g = ("binaire", t.ligne, op, g, self.addition())
        return g

    def addition(self):
        g = self.multiplication()
        while self.sym("+") or self.sym("-"):
            t = self.avancer()
            g = ("binaire", t.ligne, t.valeur, g, self.multiplication())
        return g

    def multiplication(self):
        g = self.unaire()
        while self.sym("*") or self.sym("/") or self.sym("%"):
            t = self.avancer()
            g = ("binaire", t.ligne, t.valeur, g, self.unaire())
        return g

    def unaire(self):
        if self.sym("-"):
            l = self.avancer().ligne
            return ("unaire", l, "-", self.unaire())
        return self.suffixe()

    def suffixe(self):
        e = self.primaire()
        while True:
            if self.sym("("):
                l = self.avancer().ligne
                args = []
                if not self.sym(")"):
                    args.append(self.expression())
                    while self.sym(","):
                        self.avancer()
                        args.append(self.expression())
                self.attendre("SYM", ")")
                e = ("appel", l, e, args)
            elif self.sym("["):
                l = self.avancer().ligne
                idx = self.expression()
                self.attendre("SYM", "]")
                e = ("index", l, e, idx)
            else:
                return e

    def primaire(self):
        t = self.courant()
        if t.type in ("NOMBRE", "TEXTE"):
            self.avancer()
            return ("val", t.ligne, t.valeur)
        if self.mot("true"):
            self.avancer()
            return ("val", t.ligne, True)
        if self.mot("false"):
            self.avancer()
            return ("val", t.ligne, False)
        if self.mot("nothing"):
            self.avancer()
            return ("val", t.ligne, None)
        if t.type == "NOM":
            self.avancer()
            return ("var", t.ligne, t.valeur)
        if self.sym("("):
            self.avancer()
            e = self.expression()
            self.attendre("SYM", ")")
            return e
        if self.sym("["):
            self.avancer()
            elems = []
            if not self.sym("]"):
                elems.append(self.expression())
                while self.sym(","):
                    self.avancer()
                    elems.append(self.expression())
            self.attendre("SYM", "]")
            return ("liste", t.ligne, elems)
        if self.sym("{"):
            self.avancer()
            paires = []
            if not self.sym("}"):
                while True:
                    k = self.expression()
                    self.attendre("SYM", ":")
                    paires.append((k, self.expression()))
                    if not self.sym(","):
                        break
                    self.avancer()
            self.attendre("SYM", "}")
            return ("dico", t.ligne, paires)
        trouve = t.valeur if t.valeur is not None else "end of line"
        raise ErreurLMC(f"I don't understand '{trouve}' here", t.ligne)


# ───────────────────────── Interpréteur ─────────────────────────
class Retour(Exception):
    def __init__(self, valeur):
        self.valeur = valeur


class Arret(Exception):
    pass


class Continue(Exception):
    pass


class Fonction:
    def __init__(self, nom, params, corps, env):
        self.nom, self.params, self.corps, self.env = nom, params, corps, env

    def __repr__(self):
        return f"<function {self.nom}>"


class Environnement:
    def __init__(self, parent=None):
        self.vars, self.parent = {}, parent

    def chercher(self, nom, ligne):
        e = self
        while e:
            if nom in e.vars:
                return e.vars[nom]
            e = e.parent
        raise ErreurLMC(f"variable '{nom}' does not exist", ligne)

    def definir(self, nom, valeur):
        e = self
        while e:
            if nom in e.vars:
                e.vars[nom] = valeur
                return
            e = e.parent
        self.vars[nom] = valeur


def en_texte(v):
    if v is True:
        return "true"
    if v is False:
        return "false"
    if v is None:
        return "nothing"
    if isinstance(v, float) and v.is_integer():
        return str(int(v))
    if isinstance(v, list):
        return "[" + ", ".join(repr_texte(x) for x in v) + "]"
    if isinstance(v, dict):
        return "{" + ", ".join(f"{repr_texte(k)}: {repr_texte(x)}" for k, x in v.items()) + "}"
    return str(v)


def repr_texte(v):
    return f'"{v}"' if isinstance(v, str) else en_texte(v)


def vers_nombre(v, ligne=None):
    if isinstance(v, bool):
        return int(v)
    if isinstance(v, (int, float)):
        return v
    try:
        f = float(str(v).strip().replace(",", "."))
        return int(f) if f.is_integer() and "." not in str(v) and "," not in str(v) else f
    except ValueError:
        raise ErreurLMC(f"'{v}' n'est not a number", ligne)


def _ajouter(liste, x):
    liste.append(x)
    return liste


def _retirer(liste, i):
    return liste.pop(int(i))


def _aleatoire(a, b):
    import random
    return random.randint(int(a), int(b))


def _type(v):
    if isinstance(v, bool):
        return "boolean"
    if isinstance(v, (int, float)):
        return "number"
    if isinstance(v, str):
        return "text"
    if isinstance(v, list):
        return "list"
    if isinstance(v, dict):
        return "dictionary"
    if v is None:
        return "nothing"
    return "function"


def _jeu(*a):
    raise ErreurLMC("games (window, circle, box...) need lmc.exe on Windows")


FONCTIONS_NATIVES = {
    "length": len,
    "text": en_texte,
    "number": vers_nombre,
    "add": _ajouter,
    "remove": _retirer,
    "random": _aleatoire,
    "round": lambda x, n=0: round(x, int(n)) if n else round(x),
    "sqrt": lambda x: x ** 0.5,
    "abs": abs,
    "max": lambda *a: max(a[0]) if len(a) == 1 else max(a),
    "min": lambda *a: min(a[0]) if len(a) == 1 else min(a),
    "sum": sum,
    "upper": lambda s: s.upper(),
    "lower": lambda s: s.lower(),
    "split": lambda s, sep=" ": s.split(sep),
    "join": lambda l, sep="": sep.join(en_texte(x) for x in l),
    "contains": lambda c, x: x in c,
    "reverse": lambda c: c[::-1],
    "sort": sorted,
    "keys": lambda d: list(d.keys()),
    "type": _type,
    **{n: _jeu for n in ["window", "background", "clear", "circle", "box", "line", "label", "show",
                         "key", "mouse_x", "mouse_y", "clicked", "wait", "width", "height"]},
    "distance": lambda x1, y1, x2, y2: ((x1 - x2) ** 2 + (y1 - y2) ** 2) ** 0.5,
    "touching": lambda x1, y1, r1, x2, y2, r2: ((x1 - x2) ** 2 + (y1 - y2) ** 2) ** 0.5 < r1 + r2,
}


class Interprete:
    def __init__(self, sortie=print, entree=input):
        self.globales = Environnement()
        for nom, f in FONCTIONS_NATIVES.items():
            self.globales.vars[nom] = f
        self.sortie, self.entree = sortie, entree

    def executer_code(self, code):
        arbre = Analyseur(decouper(code)).programme()
        resultat = None
        for instr in arbre:
            resultat = self.executer(instr, self.globales)
        return resultat

    def executer_bloc(self, instrs, env):
        for instr in instrs:
            self.executer(instr, env)

    def executer(self, n, env):
        genre, ligne = n[0], n[1]
        if genre == "print":
            self.sortie(" ".join(en_texte(self.evaluer(e, env)) for e in n[2]))
        elif genre == "ask":
            question = en_texte(self.evaluer(n[3], env)) + " " if n[3] else ""
            reponse = self.entree(question)
            try:
                reponse = vers_nombre(reponse)
            except ErreurLMC:
                pass
            env.definir(n[2], reponse)
        elif genre == "affecter":
            env.definir(n[2], self.evaluer(n[3], env))
        elif genre == "affecter_index":
            cible = self.evaluer(n[2], env)
            cle = self.evaluer(n[3], env)
            try:
                cible[int(cle) if isinstance(cible, list) else cle] = self.evaluer(n[4], env)
            except (IndexError, TypeError):
                raise ErreurLMC(f"cannot change item {en_texte(cle)}", ligne)
        elif genre == "if":
            branche = n[3] if self.vrai(self.evaluer(n[2], env)) else n[4]
            self.executer_bloc(branche, env)
        elif genre == "tant_que":
            garde = 0
            while self.vrai(self.evaluer(n[2], env)):
                garde += 1
                if garde > 10_000_000:
                    raise ErreurLMC("infinite loop detected", ligne)
                try:
                    self.executer_bloc(n[3], env)
                except Arret:
                    break
                except Continue:
                    continue
        elif genre == "for":
            debut = vers_nombre(self.evaluer(n[3], env), ligne)
            fin = vers_nombre(self.evaluer(n[4], env), ligne)
            pas = vers_nombre(self.evaluer(n[5], env), ligne) if n[5] else (1 if fin >= debut else -1)
            if pas == 0:
                raise ErreurLMC("step cannot be 0", ligne)
            i = debut
            while (pas > 0 and i <= fin) or (pas < 0 and i >= fin):
                env.definir(n[2], i)
                try:
                    self.executer_bloc(n[6], env)
                except Arret:
                    break
                except Continue:
                    pass
                i += pas
        elif genre == "pour_chaque":
            collection = self.evaluer(n[3], env)
            if not isinstance(collection, (list, str, dict)):
                raise ErreurLMC("'for each' needs a list, a text or a dictionary", ligne)
            for x in list(collection):
                env.definir(n[2], x)
                try:
                    self.executer_bloc(n[4], env)
                except Arret:
                    break
                except Continue:
                    pass
        elif genre == "repeter":
            for _ in range(int(vers_nombre(self.evaluer(n[2], env), ligne))):
                try:
                    self.executer_bloc(n[3], env)
                except Arret:
                    break
                except Continue:
                    pass
        elif genre == "function":
            env.definir(n[2], Fonction(n[2], n[3], n[4], env))
        elif genre == "return":
            raise Retour(self.evaluer(n[2], env) if n[2] else None)
        elif genre == "arreter":
            raise Arret()
        elif genre == "continue":
            raise Continue()
        elif genre == "expr":
            return self.evaluer(n[2], env)

    @staticmethod
    def vrai(v):
        return bool(v)

    def evaluer(self, n, env):
        genre, ligne = n[0], n[1]
        if genre == "val":
            return n[2]
        if genre == "var":
            return env.chercher(n[2], ligne)
        if genre == "liste":
            return [self.evaluer(e, env) for e in n[2]]
        if genre == "dico":
            return {self.evaluer(k, env): self.evaluer(v, env) for k, v in n[2]}
        if genre == "unaire":
            v = self.evaluer(n[3], env)
            if n[2] == "not":
                return not self.vrai(v)
            return -vers_nombre(v, ligne)
        if genre == "binaire":
            op = n[2]
            if op == "and":
                g = self.evaluer(n[3], env)
                return self.evaluer(n[4], env) if self.vrai(g) else g
            if op == "or":
                g = self.evaluer(n[3], env)
                return g if self.vrai(g) else self.evaluer(n[4], env)
            a, b = self.evaluer(n[3], env), self.evaluer(n[4], env)
            return self.operation(op, a, b, ligne)
        if genre == "index":
            cible, idx = self.evaluer(n[2], env), self.evaluer(n[3], env)
            try:
                return cible[int(idx) if isinstance(cible, (list, str)) else idx]
            except (IndexError, KeyError):
                raise ErreurLMC(f"item {repr_texte(idx)} does not exist", ligne)
            except TypeError:
                raise ErreurLMC("[ ] only works on a list, a text or a dictionary", ligne)
        if genre == "appel":
            f = self.evaluer(n[2], env)
            args = [self.evaluer(a, env) for a in n[3]]
            return self.appeler(f, args, ligne)
        raise ErreurLMC(f"noeud inconnu {genre}", ligne)

    def operation(self, op, a, b, ligne):
        try:
            if op == "+":
                if isinstance(a, str) or isinstance(b, str):
                    return en_texte(a) + en_texte(b)
                return a + b
            if op == "-":
                return a - b
            if op == "*":
                return a * b
            if op == "/":
                if b == 0:
                    raise ErreurLMC("division by zero", ligne)
                r = a / b
                return int(r) if isinstance(r, float) and r.is_integer() else r
            if op == "%":
                return a % b
            if op == "==":
                return a == b
            if op == "!=":
                return a != b
            if op == "<":
                return a < b
            if op == ">":
                return a > b
            if op == "<=":
                return a <= b
            if op == ">=":
                return a >= b
        except TypeError:
            raise ErreurLMC(f"cannot do '{op}' between {_type(a)} and {_type(b)}", ligne)

    def appeler(self, f, args, ligne):
        if isinstance(f, Fonction):
            if len(args) != len(f.params):
                raise ErreurLMC(f"'{f.nom}' expects {len(f.params)} argument(s), got {len(args)}", ligne)
            env = Environnement(f.env)
            for p, a in zip(f.params, args):
                env.vars[p] = a
            try:
                self.executer_bloc(f.corps, env)
            except Retour as r:
                return r.valeur
            return None
        if callable(f):
            try:
                return f(*args)
            except ErreurLMC:
                raise
            except Exception as e:
                raise ErreurLMC(f"problem in function : {e}", ligne)
        raise ErreurLMC(f"{en_texte(f)} is not a function", ligne)


# ───────────────────────── CLI ─────────────────────────
def repl():
    print(f"LMC {VERSION} — type 'quit' to exit.")
    interp = Interprete()
    tampon = []
    while True:
        try:
            ligne = input("... " if tampon else ">>> ")
        except (EOFError, KeyboardInterrupt):
            print()
            break
        if ligne.strip() == "quit" and not tampon:
            break
        tampon.append(ligne)
        code = "\n".join(tampon)
        try:
            resultat = interp.executer_code(code)
            tampon = []
            if resultat is not None and not isinstance(resultat, Fonction):
                print(en_texte(resultat))
        except ErreurLMC as e:
            if "missing 'end'" in str(e) or "missing 'else'" in str(e):
                continue  # bloc pas encore fini : on attend la suite
            print(e)
            tampon = []


def main():
    for flux in (sys.stdout, sys.stderr, sys.stdin):
        try:
            flux.reconfigure(encoding="utf-8")
        except Exception:
            pass
    if len(sys.argv) < 2:
        repl()
        return
    if sys.argv[1] in ("--version", "-v"):
        print(f"LMC {VERSION}")
        return
    try:
        with open(sys.argv[1], encoding="utf-8") as f:
            code = f.read()
    except FileNotFoundError:
        print(f"File not found: {sys.argv[1]}")
        sys.exit(1)
    try:
        Interprete().executer_code(code)
    except ErreurLMC as e:
        print(e, file=sys.stderr)
        sys.exit(1)
    except RecursionError:
        print("Error: too many nested function calls (endless recursion?)", file=sys.stderr)
        sys.exit(1)


if __name__ == "__main__":
    main()
