# Logica de reconocimiento de nombres (sin dependencias de Ableton).
import re
import unicodedata


def normalize(text):
    """'Guitarra_Acústica2' -> 'guitarra acustica 2'"""
    if not text:
        return ""
    text = re.sub(r"([a-z])([A-Z])", r"\1 \2", text)          # LeadVox -> Lead Vox
    text = unicodedata.normalize("NFKD", text)
    text = "".join(c for c in text if not unicodedata.combining(c))
    text = text.lower()
    text = re.sub(r"([a-z])([0-9])", r"\1 \2", text)           # kick1 -> kick 1
    text = re.sub(r"([0-9])([a-z])", r"\1 \2", text)
    text = re.sub(r"[^a-z0-9]+", " ", text)
    return " " + text.strip() + " "


class Rule(object):
    def __init__(self, name, color, keywords):
        self.name = name
        self.color = color
        self.keywords = []
        for k in keywords:
            n = normalize(k).strip()
            if n:
                self.keywords.append(n)

    def matches(self, norm):
        for k in self.keywords:
            # Palabras cortas (bd, hh, gtr, vox...) o frases: deben ser palabra completa.
            if len(k) <= 3 or " " in k:
                if (" " + k + " ") in norm:
                    return True
            elif k in norm:
                return True
        return False


def parse_rules(text):
    rules = []
    for line in text.splitlines():
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        parts = [p.strip() for p in line.split("|")]
        if len(parts) < 3:
            continue
        c = parts[1].lstrip("#").strip()
        try:
            if len(c) <= 2:
                # Numero de opcion de la paleta de Ableton (1 = primera arriba a la izquierda)
                color = ("index", int(c) - 1)
            else:
                color = ("rgb", int(c, 16))
        except ValueError:
            continue
        words = [w.strip() for w in parts[2].split(",") if w.strip()]
        rules.append(Rule(parts[0], color, words))
    return rules


def load_rules(path):
    with open(path, encoding="utf-8") as f:
        return parse_rules(f.read())


def match(name, rules):
    """Devuelve la primera regla (en el orden del archivo) que coincide, o None."""
    norm = normalize(name)
    if not norm.strip():
        return None
    for r in rules:
        if r.matches(norm):
            return r
    return None


# ---------- numeracion de canales ----------
_LEADING_NUM = re.compile(r"^\s*\d+")


def numbered_name(name, position):
    """Devuelve el nombre nuevo con '#' delante, o None si ya esta bien.
    position = numero de canal (1, 2, 3...)."""
    name = name or ""
    if name.lstrip().startswith("#"):
        return None
    if _LEADING_NUM.match(name):
        return None                  # ya trae un numero al inicio: no se toca
    name = name.strip()
    return "# " + name if name else "#"


def is_command(name):
    return normalize(name).strip() in ("numerar", "numerar canales", "numerar pistas")


def parse_options(text):
    opts = {}
    for line in text.splitlines():
        line = line.strip()
        if not line or line.startswith("#") or "|" in line or "=" not in line:
            continue
        k, v = line.split("=", 1)
        opts[normalize(k).strip()] = normalize(v).strip()
    return opts


def load_options(path):
    with open(path, encoding="utf-8") as f:
        return parse_options(f.read())
