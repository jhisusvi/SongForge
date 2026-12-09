"""Silabas en espanol (reglas basicas) y reparto de la letra sobre las notas."""
import re

STRONG = set("aeoáéóíú")
WEAK = set("iuü")
VOWELS = STRONG | WEAK
INSEP = {"gu", "qu", "pl", "bl", "fl", "cl", "gl", "kl", "pr", "br", "fr", "cr", "gr", "kr", "tr", "dr", "ch", "ll", "rr", "tl"}


def _is_vowel(word, i):
    c = word[i]
    if c == "u" and 0 < i < len(word) - 1 and word[i - 1] in "gq" and word[i + 1] in "eiéí":
        return False                      # gue, gui, que, qui: la u no suena
    if c in VOWELS:
        return True
    return c == "y" and (i == len(word) - 1 or word[i + 1] not in VOWELS) and i > 0


def syllabify(word):
    w = word.lower()
    if not w:
        return []
    # nucleos vocalicos (diptongos / triptongos juntos; dos fuertes = hiato)
    parts, i, n = [], 0, len(w)
    groups = []  # (tipo, texto)
    while i < n:
        if _is_vowel(w, i):
            j = i + 1
            while j < n and _is_vowel(w, j) and not (w[j - 1] in STRONG and w[j] in STRONG) \
                    and not (w[j] in "íú" or w[j - 1] in "íú"):
                j += 1
            groups.append(("v", w[i:j]))
            i = j
        else:
            j = i
            while j < n and not _is_vowel(w, j):
                j += 1
            groups.append(("c", w[i:j]))
            i = j
    # junta consonantes con las vocales segun las reglas
    sylls, cur, cur_v = [], "", False
    for k, (t, txt) in enumerate(groups):
        if t == "v":
            if cur_v:
                sylls.append(cur)
                cur = ""
            cur += txt
            cur_v = True
            continue
        cur_v_before = cur_v
        cur_v = False
        has_next_vowel = k + 1 < len(groups)
        if not cur or not has_next_vowel:
            cur += txt
            cur_v = cur_v_before
            continue
        if len(txt) == 1:
            sylls.append(cur); cur = txt
        elif len(txt) == 2:
            if txt in INSEP:
                sylls.append(cur); cur = txt
            else:
                sylls.append(cur + txt[0]); cur = txt[1]
        elif len(txt) == 3:
            if txt[1:] in INSEP:
                sylls.append(cur + txt[0]); cur = txt[1:]
            else:
                sylls.append(cur + txt[:2]); cur = txt[2]
        else:
            sylls.append(cur + txt[:2]); cur = txt[2:]
    if cur:
        if sylls and not cur_v:
            sylls[-1] += cur
        else:
            sylls.append(cur)
    return sylls


def assign_lyrics(notes, words, spb):
    """notes: [{start,len,pitch,sec,secEnd}], words: [[texto, ini, fin]] en segundos. Pone 'lyric' en cada nota."""
    for nt in notes:
        nt["lyric"] = ""
    used = [False] * len(notes)
    for text, ws, we in words:
        clean = re.sub(r"[^\wáéíóúüñ]", "", text.lower())
        if not clean:
            continue
        syl = syllabify(clean) or [clean]
        idx = [i for i, nt in enumerate(notes) if not used[i] and nt["sec"] >= ws - 0.12 and nt["sec"] < we - 0.03]
        if not idx:
            # sin nota propia: la mas cercana libre despues del inicio
            cand = [i for i, nt in enumerate(notes) if not used[i] and abs(nt["sec"] - ws) < 0.35]
            idx = cand[:1]
        if not idx:
            continue
        if len(idx) >= len(syl):
            for k, s in enumerate(syl):
                notes[idx[k]]["lyric"] = s
            for i in idx[len(syl):]:
                notes[i]["lyric"] = "+"
        else:
            for k, i in enumerate(idx[:-1]):
                notes[i]["lyric"] = syl[k]
            notes[idx[-1]]["lyric"] = "".join(syl[len(idx) - 1:])
        for i in idx:
            used[i] = True
    # notas sin palabra: si van pegadas a la anterior, alargan su vocal
    for i, nt in enumerate(notes):
        if not nt["lyric"]:
            prev = notes[i - 1] if i > 0 else None
            nt["lyric"] = "+" if prev is not None and nt["sec"] - prev["secEnd"] < 0.2 else "la"
    return notes
