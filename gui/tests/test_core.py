import shutil, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from cocvr_config.inifile import IniFile
from cocvr_config.model import Schema

INI = Path(__file__).resolve().parents[2] / "src" / "cocvr" / "cocvr.ini"


def test_roundtrip_identico_sem_edicao(tmp_path):
    raw = INI.read_bytes()
    ini = IniFile.load(INI)
    assert ini.dumps().encode() == raw


def test_roundtrip_crlf(tmp_path):
    p = tmp_path / "a.ini"
    p.write_bytes(b"; c\r\n[A]\r\nx=1\r\n; z\r\ny=2\r\n")
    ini = IniFile.load(p)
    ini.set("A", "x", "5")
    ini.save(p)
    assert p.read_bytes() == b"; c\r\n[A]\r\nx=5\r\n; z\r\ny=2\r\n"


def test_edicao_preserva_resto():
    ini = IniFile.load(INI)
    antes = ini.lines[:]
    ini.set("VR", "ScreenWidthCm", "300")
    mudou = [i for i, (a, b) in enumerate(zip(antes, ini.lines)) if a != b]
    assert len(mudou) == 1 and ini.lines[mudou[0]] == "ScreenWidthCm=300"
    assert len(antes) == len(ini.lines)


def test_chave_desconhecida_e_ordem(tmp_path):
    p = tmp_path / "a.ini"
    p.write_text("[A]\nzz=9\nx=1\n\n[B]\n; nota\nq=2\n", encoding="utf-8")
    ini = IniFile.load(p)
    ini.set("A", "x", "7")
    ini.set("A", "novo", "1")  # ausente: entra no fim da secao A
    ini.set("C", "k", "v")     # secao nova no fim
    ini.save(p)
    assert p.read_text(encoding="utf-8") == "[A]\nzz=9\nx=7\nnovo=1\n\n[B]\n; nota\nq=2\n\n[C]\nk=v\n"


def test_comentario_com_igual_nao_e_chave():
    ini = IniFile("[A]\n; foo=1\nfoo=2\n")
    assert ini.get("A", "foo") == "2"


def test_todas_as_chaves_do_ini_estao_no_esquema():
    s = Schema()
    faltam = [(sec, k) for sec, k, _ in IniFile.load(INI).items() if s.find(sec, k) is None]
    assert not faltam, faltam


def test_defaults_do_esquema_batem_com_o_ini_ou_estao_na_faixa():
    s = Schema()
    ini = IniFile.load(INI)
    for e in s.entries:
        assert e.min is None or e.default == "" or isinstance(e.default, str) or e.min <= e.default <= e.max, e.id
    assert all(e.d["tip"].strip() for e in s.entries)
    assert all(e.d["label"].strip() for e in s.entries)
    assert all(e.tab in s.tabs for e in s.entries)
    for e in s.entries:
        if e.depends:
            assert e.depends["key"] in s.by_id, e.id


def test_faixa_limita():
    s = Schema()
    e = s.by_id["VR.EyeOffsetCm"]
    assert e.parse("999") == 60 and e.parse("-999") == -60 and e.parse("11") == 11
    assert e.parse("abc") == 0
    assert s.by_id["Controls.Deadzone"].format(500) == "90"


def test_dependencias():
    s = Schema()
    v = {"VR.Enable": 0}
    ok, why = s.dep_state(s.by_id["VR.Stereo"], v)
    assert not ok and why
    v["VR.Enable"] = 1
    assert s.dep_state(s.by_id["VR.Stereo"], v)[0]
    # cadeia: Shadows -> BeamModel -> Albedo -> DepthINTZ -> ForceNoMSAA
    v.update({"Light.ForceNoMSAA": 0, "Light.DepthINTZ": 1, "Light.Albedo": 1, "Light.BeamModel": 1, "Light.Shadows": 1})
    assert not s.dep_state(s.by_id["Light.ShadowSize"], v)[0]
