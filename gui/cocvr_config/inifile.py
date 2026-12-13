"""Leitura/gravacao do cocvr.ini no lugar: so troca o valor das chaves editadas.

Comentarios, linhas em branco, ordem, estilo de quebra de linha e chaves
desconhecidas ficam como estao. Uma chave ausente e acrescentada ao fim da
sua secao (ou a secao e criada no fim do arquivo).
"""
from __future__ import annotations

import re
from pathlib import Path

_SEC = re.compile(r"^\s*\[([^\]]+)\]\s*$")
_KEY = re.compile(r"^(\s*)([^=;\s][^=]*?)(\s*=\s*)(.*?)(\s*)$")


class IniFile:
    def __init__(self, text: str = "", newline: str = "\n"):
        self.newline = newline
        self.final_newline = text.endswith(("\n", "\r"))
        self.lines = text.splitlines()
        self._index()

    # -- E/S ---------------------------------------------------------------
    @classmethod
    def load(cls, path) -> "IniFile":
        raw = Path(path).read_bytes()
        text = raw.decode("utf-8", errors="surrogateescape")
        nl = "\r\n" if "\r\n" in text else "\n"
        return cls(text, nl)

    def dumps(self) -> str:
        out = self.newline.join(self.lines)
        if self.final_newline and self.lines:
            out += self.newline
        return out

    def save(self, path) -> None:
        data = self.dumps().encode("utf-8", errors="surrogateescape")
        p = Path(path)
        tmp = p.with_name(p.name + ".tmp")
        tmp.write_bytes(data)
        tmp.replace(p)

    # -- indice ------------------------------------------------------------
    def _index(self) -> None:
        self._pos: dict[tuple[str, str], int] = {}
        self._sec_end: dict[str, int] = {}  # ultima linha util da secao
        self._sec_order: list[str] = []
        sec = ""
        for i, line in enumerate(self.lines):
            m = _SEC.match(line)
            if m:
                sec = m.group(1).strip()
                if sec not in self._sec_end:
                    self._sec_order.append(sec)
                self._sec_end[sec] = i
                continue
            m = _KEY.match(line)
            if m and not line.lstrip().startswith(";"):
                self._pos.setdefault((sec.lower(), m.group(2).strip().lower()), i)
                self._sec_end[sec] = i

    # -- consulta ----------------------------------------------------------
    def get(self, section: str, key: str, default=None):
        i = self._pos.get((section.lower(), key.lower()))
        if i is None:
            return default
        return _KEY.match(self.lines[i]).group(4)

    def items(self):
        """(secao, chave, valor) de todas as chaves, na ordem do arquivo."""
        sec = ""
        seen = set()
        for i, line in enumerate(self.lines):
            m = _SEC.match(line)
            if m:
                sec = m.group(1).strip()
                continue
            m = _KEY.match(line)
            if m and not line.lstrip().startswith(";"):
                k = (sec.lower(), m.group(2).strip().lower())
                if k in seen or self._pos.get(k) != i:
                    continue
                seen.add(k)
                yield sec, m.group(2).strip(), m.group(4)

    # -- alteracao ---------------------------------------------------------
    def set(self, section: str, key: str, value: str) -> bool:
        """Grava o valor. Devolve True se algo mudou no texto."""
        value = str(value)
        i = self._pos.get((section.lower(), key.lower()))
        if i is not None:
            m = _KEY.match(self.lines[i])
            if m.group(4) == value:
                return False
            self.lines[i] = f"{m.group(1)}{m.group(2)}{m.group(3)}{value}{m.group(5)}"
            return True
        new = f"{key}={value}"
        sec_i = next((s for s in self._sec_end if s.lower() == section.lower()), None)
        if sec_i is None:
            if self.lines and self.lines[-1].strip():
                self.lines.append("")
            self.lines += [f"[{section}]", new]
            self.final_newline = True
        else:
            self.lines.insert(self._sec_end[sec_i] + 1, new)
        self._index()
        return True
