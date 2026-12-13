"""Esquema, validacao e dependencias (sem Qt)."""
from __future__ import annotations

import json
import os
import re
from pathlib import Path

SCHEMA_PATH = Path(__file__).with_name("schema.json")
INI_NAME = "cocvr.ini"


def load_schema(path=SCHEMA_PATH) -> dict:
    return json.loads(Path(path).read_text(encoding="utf-8"))


class Entry:
    def __init__(self, d: dict):
        self.d = d
        self.section, self.key, self.tab = d["section"], d["key"], d["tab"]
        self.type = d["type"]
        self.default = d["default"]
        self.min, self.max = d.get("min"), d.get("max")
        self.options = d.get("options")
        self.depends = d.get("depends")
        self._pat = re.compile(d["pattern"]) if "pattern" in d else None

    @property
    def id(self) -> str:
        return f"{self.section}.{self.key}"

    def matches(self, section: str, key: str) -> bool:
        if section.lower() != self.section.lower():
            return False
        if self._pat:
            return bool(self._pat.match(key))
        return key.lower() == self.key.lower()

    # -- valores -------------------------------------------------------------
    def parse(self, text: str):
        """Texto do ini -> valor tipado, limitado a faixa. Texto invalido -> padrao."""
        t = (text or "").strip()
        try:
            if self.type in ("bool", "int", "vk"):
                v = int(float(t))
            elif self.type == "float":
                v = float(t.replace(",", "."))
            elif self.type == "choice":
                return t if any(o[0] == t for o in self.options) else str(self.default)
            else:
                return t
        except ValueError:
            return self.default
        return self.clamp(v)

    def clamp(self, v):
        if self.min is not None:
            v = max(self.min, v)
        if self.max is not None:
            v = min(self.max, v)
        return v

    def format(self, v) -> str:
        if self.type == "float":
            return f"{float(v):g}"
        if self.type in ("bool", "int", "vk"):
            return str(int(self.clamp(int(v))))
        return str(v)

    def is_default(self, v) -> bool:
        return self.format(v) == self.format(self.parse(str(self.default)))


class Schema:
    def __init__(self, data: dict | None = None):
        data = data or load_schema()
        self.tabs: list[str] = data["tabs"]
        self.entries = [Entry(e) for e in data["entries"]]
        self.by_id = {e.id: e for e in self.entries}

    def find(self, section: str, key: str):
        for e in self.entries:
            if e.matches(section, key):
                return e
        return None

    def tab_entries(self, tab: str):
        return [e for e in self.entries if e.tab == tab]

    def dep_state(self, e: Entry, values: dict):
        """(habilitado, motivo). `values` mapeia id -> valor tipado."""
        d = e.depends
        if not d:
            return True, ""
        dep = self.by_id.get(d["key"])
        cur = values.get(d["key"], dep.default if dep else 0)
        if "equals" in d:
            ok = str(cur) == str(d["equals"])
        else:
            ok = bool(float(cur))
        # dependencia em cadeia: se o pai tambem esta desabilitado, este tambem
        if ok and dep is not None:
            ok, _ = self.dep_state(dep, values)
            if not ok:
                return False, d["why"]
        return ok, ("" if ok else d["why"])


# -- localizar o ini do jogo -------------------------------------------------
def candidate_dirs() -> list[Path]:
    out: list[Path] = []
    here = Path(os.path.abspath(os.sys.argv[0] if getattr(os.sys, "frozen", False) else __file__)).parent
    out += [here, here.parent, Path.cwd()]
    try:
        import winreg
        for sub in (r"SOFTWARE\WOW6432Node\GOG.com\Games\1189711155", r"SOFTWARE\GOG.com\Games\1189711155"):
            try:
                with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, sub) as k:
                    out.append(Path(winreg.QueryValueEx(k, "path")[0]) / "Engine" / "scripts")
            except OSError:
                pass
    except ImportError:
        pass
    out.append(Path(r"C:\GOG Games\Call of Cthulhu - DCotE\Engine\scripts"))
    return out


def find_ini() -> Path | None:
    for d in candidate_dirs():
        p = d / INI_NAME
        if p.is_file():
            return p
    return None


def game_running() -> bool:
    """True se o CoCMainWin32.exe estiver em execucao (so Windows)."""
    try:
        import subprocess
        r = subprocess.run(["tasklist", "/FI", "IMAGENAME eq CoCMainWin32.exe", "/NH"],
                           capture_output=True, text=True, timeout=5,
                           creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
        return "CoCMainWin32.exe" in r.stdout
    except Exception:
        return False
