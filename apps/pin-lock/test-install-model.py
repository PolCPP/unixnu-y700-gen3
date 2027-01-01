#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Non-root model of the PIN Lock kit installer's complete shell flow.

Run: python3 apps/pin-lock/test-install-model.py

Known absolute install destinations are relocated into fresh temporary folders.
A restricted PATH models macOS auth, launchd, privilege and file mutations.
No real authorization database, installed apps, PIN or launchd are accessed.
This is a regression model of this repository's known installer, not a sandbox
for an arbitrary or malicious shell program.
"""
import json
import os
from pathlib import Path
import plistlib
import re
import shutil
import stat
import subprocess
import sys
import tempfile

SYNTHETIC_AUTH = plistlib.dumps({"mechanisms": ["loginwindow:login"]})
USER = "modelowner"
RULES = ("system.login.console", "system.login.screensaver")
ABSOLUTE = re.compile(r"(?<![A-Za-z0-9_/])/(Library|Applications|usr/local/bin)(?=/|[\"; \n]|$)")
BLOCK = (
    "# Install the shipped sleep-lock agent on a fresh installation; preserve existing user settings.\n"
    'if [ ! -e "$A" ] && [ ! -L "$A" ]; then\n'
    '  [ -d "${A%/*}" ] || install -d -m 755 -o "$U" "${A%/*}"\n'
    '  install -m 644 -o "$U" local.pinlock.agent.plist "$A"\n'
    "fi\n"
)


def mock_tool(name, args):
    root = Path(os.environ["MODEL_ROOT"]).resolve()
    assert root.parent.name.startswith("pin-install-model-") and root.name in ("pre-fix", "fresh", "existing-agent", "dangling-agent")
    home = root / "home"

    # Reject modeled writes outside the case, including symlink targets.
    def contained(arg):
        p = Path(arg)
        assert p.resolve().is_relative_to(root) and p.resolve() != root, arg
        return p

    with (root / "calls.jsonl").open("a") as log:
        log.write(json.dumps([name, *args]) + "\n")

    if name == "id":
        assert args == ["-un", "501"]
        print(USER)
    elif name == "dscl":
        assert args == [".", "-read", "/Users/" + USER, "NFSHomeDirectory"]
        print("NFSHomeDirectory:", home)
    elif name == "security":
        assert len(args) == 3 and args[:2] == ["authorizationdb", "read"] and args[2] in RULES
        sys.stdout.buffer.write(SYNTHETIC_AUTH)
    elif name == "plutil":
        assert args[:2] == ["-lint", "-s"]
        plistlib.loads(contained(args[-1]).read_bytes())
    elif name == "launchctl":
        assert args[0] in ("bootout", "bootstrap", "print")
        if args[0] == "bootstrap":
            contained(args[-1])
        if args[0] == "print":
            print("state = running\npid = 1234")
    elif name == "pkill":
        assert args == ["-x", "pin-lock"]
    elif name == "sleep":
        assert args == ["1"]
    elif name == "chown":
        paths = args[2:] if args[0] == "-R" else args[1:]
        for p in paths:
            contained(p)
    elif name == "mkdir":
        assert args[0] == "-p"
        for p in args[1:]:
            contained(p).mkdir(parents=True, exist_ok=True)
    elif name == "chmod":
        mode = int(args[0], 8)
        for p in args[1:]:
            contained(p).chmod(mode)
    elif name == "cp":
        recursive = args[0] == "-R"
        operands = args[1:] if recursive else args
        sources, dest = operands[:-1], contained(operands[-1])
        assert sources
        for x in sources:
            src = contained(x)
            target = contained(dest / src.name if dest.is_dir() else dest)
            if recursive:
                assert src.is_dir()
                shutil.copytree(src, target)
            else:
                assert src.is_file()
                shutil.copy2(src, target)
    elif name == "mv":
        assert len(args) == 2
        contained(args[0]).rename(contained(args[1]))
    elif name == "touch":
        for p in args:
            contained(p).touch()
    elif name == "rm":
        assert args[0] in ("-rf", "-f")
        for p in args[1:]:
            target = contained(p)
            if target.is_symlink() or target.is_file():
                target.unlink()
            elif target.is_dir():
                assert args[0] == "-rf"
                shutil.rmtree(target)
    elif name == "install":
        # Model the requested BSD install mode/owner, without chowning.
        if args[:5] == ["-d", "-m", "755", "-o", USER]:
            assert len(args) == 6
            target = contained(args[-1])
            target.mkdir(parents=True)
            target.chmod(0o755)
        else:
            assert args[:4] == ["-m", "644", "-o", USER] and len(args) == 6
            src, target = contained(args[-2]), contained(args[-1])
            shutil.copyfile(src, target)
            target.chmod(0o644)
    else:
        raise AssertionError("unexpected model command: " + name)


def run_case(parent, name, installer, plist, existing):
    root = (parent / name).resolve()
    root.mkdir()
    home = root / "home"
    kit = root / "kit"
    tools = root / "bin"
    for p in (home, kit, tools, root / "Library/LaunchDaemons", root / "Applications"):
        p.mkdir(parents=True)

    launcher = '#!/bin/sh\nexec "$MODEL_PYTHON" "$MODEL_TEST" --model-tool "${0##*/}" "$@"\n'
    mocks = ("id", "dscl", "security", "plutil", "launchctl", "pkill", "sleep",
             "chown", "mkdir", "chmod", "cp", "mv", "touch", "rm", "install")
    for name_ in mocks:
        helper = tools / name_
        helper.write_text(launcher)
        helper.chmod(0o755)
    # PATH exposes only the model and these read-only shell helpers.
    for name_ in ("awk", "grep", "head", "dirname", "ls"):
        found = shutil.which(name_)
        assert found, name_
        (tools / name_).symlink_to(found)

    # Synthetic unpacked kit with the exact original shipped agent plist.
    for name_ in ("OPDUnlockPlugin.bundle", "PIN Lock.app"):
        (kit / name_).mkdir()
    for name_ in ("opd-unlockd", "restore_authdb.sh", "opd-unlock-ctl",
                  "org.unixnu.opd-unlockd.plist"):
        (kit / name_).write_text("synthetic model package file\n")
    (kit / "local.pinlock.agent.plist").write_bytes(plist)
    agent = home / "Library/LaunchAgents/local.pinlock.agent.plist"
    if existing != "none":
        agent.parent.mkdir(parents=True)
        if existing == "custom":
            custom = plistlib.dumps({"Label": "local.pinlock.agent", "KeepAlive": False})
            agent.write_bytes(custom)
        else:
            assert existing == "dangling"
            agent.symlink_to(agent.parent / "missing")

    # Execute full shell flow in the model. Production script is unchanged.
    script = ABSOLUTE.sub(lambda m: str(root) + "/" + m.group(1), installer)
    assert not ABSOLUTE.search(script), "unrelocated install destination"
    model_script = kit / "install-model.sh"
    model_script.write_text(script)
    env = dict(os.environ, HOME=str(home), PATH=str(tools),
               MODEL_ROOT=str(root), MODEL_PYTHON=sys.executable,
               MODEL_TEST=str(Path(__file__).resolve()))
    proc = subprocess.run(["/bin/sh", str(model_script)], cwd=kit, env=env,
                          capture_output=True, text=True)
    assert proc.returncode == 0, (name, proc.stderr, proc.stdout)
    assert "INSTALLED" in proc.stdout
    calls = [json.loads(line) for line in (root / "calls.jsonl").read_text().splitlines()]
    gui = ["launchctl", "bootstrap", "gui/501", str(agent)]
    system = ["launchctl", "bootstrap", "system",
              str(root / "Library/LaunchDaemons/org.unixnu.opd-unlockd.plist")]
    assert system in calls
    assert [c for c in calls if c[0] == "security"] == [
        ["security", "authorizationdb", "read", rule] for rule in RULES]
    for rule in RULES:
        assert (home / ("login-backup-" + rule + ".plist")).read_bytes() == SYNTHETIC_AUTH

    if name == "pre-fix":
        assert not agent.exists() and gui not in calls
    elif existing == "none":
        assert agent.read_bytes() == plist
        assert stat.S_IMODE(agent.stat().st_mode) == 0o644
        assert stat.S_IMODE(agent.parent.stat().st_mode) == 0o755
        assert gui in calls
    elif existing == "custom":
        assert agent.read_bytes() == custom and gui in calls
    else:
        assert agent.is_symlink() and not (agent.parent / "missing").exists()
        assert gui not in calls
    print(name + ": PASS")


def main():
    if not __debug__ or os.geteuid() == 0:
        raise SystemExit("Run this model as an ordinary user with assertions enabled.")
    if len(sys.argv) > 1 and sys.argv[1] == "--model-tool":
        mock_tool(sys.argv[2], sys.argv[3:])
        return
    source = Path(__file__).resolve().parent
    installer = (source / "install.sh").read_text()
    agent = (source / "app/local.pinlock.agent.plist").read_bytes()
    assert installer.count(BLOCK) == 1, "installer block changed; review the model"
    before = installer.replace(BLOCK, "", 1)
    with tempfile.TemporaryDirectory(prefix="pin-install-model-") as temp:
        root = Path(temp).resolve()
        run_case(root, "pre-fix", before, agent, "none")
        run_case(root, "fresh", installer, agent, "none")
        run_case(root, "existing-agent", installer, agent, "custom")
        run_case(root, "dangling-agent", installer, agent, "dangling")
    print("4 cases passed (model only; no actual authorization or launchd calls)")


if __name__ == "__main__":
    main()
