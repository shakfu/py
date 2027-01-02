"""regression tests for python version support in buildpy"""
import pathlib
import sys

import pytest


@pytest.mark.parametrize("version", ["3.14.3", "3.15.2"])
def test_buildpy_supports_version(version):
    sys.path.insert(0, str(pathlib.Path(__file__).parents[3] / "scripts"))
    import buildpy
    assert buildpy.PythonBuilder(version=version).get_config() is not None


def test_buildpy_315_builds_expat_through_configure():
    sys.path.insert(0, str(pathlib.Path(__file__).parents[3] / "scripts"))
    import buildpy
    cfg = buildpy.PythonBuilder(version="3.15.2").get_config().cfg
    assert "-DXML_DEV_URANDOM" not in cfg["extensions"]["pyexpat"]
    assert "_math_integer" in cfg["shared"]


@pytest.mark.skipif(sys.platform != "darwin", reason="framework builds are macOS only")
def test_framework_links_work_after_a_move(tmp_path, monkeypatch):
    sys.path.insert(0, str(pathlib.Path(__file__).parents[3] / "scripts"))
    import buildpy
    support = tmp_path / "support"
    prefix = support / "Python.framework" / "Versions" / "3.13"
    (prefix / "bin").mkdir(parents=True)
    (prefix / "Python").touch()
    (prefix / "bin" / "python3.13").write_text("program")
    (support / "bin").mkdir()
    (support / "bin" / "python3.13").symlink_to(prefix / "bin" / "python3.13")

    monkeypatch.setattr(buildpy.PythonBuilder, "prefix", prefix)
    monkeypatch.setattr(buildpy.PythonBuilder, "cmd", lambda *args, **kwargs: None)
    monkeypatch.setattr(buildpy.PythonBuilder, "build_type", "framework")
    builder = buildpy.PythonBuilder(version="3.13.15", is_max_package=True)
    builder.make_relocatable()

    moved = support.rename(tmp_path / "moved")
    assert str((moved / "bin").readlink()) == "Python.framework/Versions/3.13/bin"
    assert (moved / "bin" / "python3.13").read_text() == "program"

    # a rebuild removes the link: CPython's install cannot create a folder there
    monkeypatch.setattr(buildpy.PythonBuilder, "prefix", moved / prefix.relative_to(support))
    builder.install()
    assert not (moved / "bin").is_symlink()
