"""
**forge.py — drive an Unreal project from the command line** (for you, CI, or an AI agent such as Claude Code).

    python Plugins/Forge/Tools/forge.py env                       what was found (engine, project, editor running?)
    python Plugins/Forge/Tools/forge.py build [--clean]           build <Project>Editor, print only errors / warnings
    python Plugins/Forge/Tools/forge.py run "<cmd>" ["<cmd>" …]    start the editor, run console commands (Forge.* · WB.* · LB.* · py …),
                                                                   print Saved/Forge/request.log, close it   [--wait N] [--stay]
    python Plugins/Forge/Tools/forge.py run --file cmds.txt       same, commands from a file (one per line, `;` comments)
    python Plugins/Forge/Tools/forge.py py <script.py> [args…]    editor Python, headless (-run=pythonscript)

Standard library only (Python 3.8+). Finds things instead of hard-coding paths — the same command works on every machine:
engine = `FORGE_UE_ROOT` → the `.uproject` EngineAssociation in the registry (launcher installs + source builds) → common folders on
every drive; project = nearest `*.uproject` above the current folder (or `FORGE_PROJECT`).
"""
import glob
import json
import os
import string
import subprocess
import sys
import time

# 파이프로 나갈 때(에이전트 셸 · 로그) 윈도 기본 인코딩(cp949)은 `—` 같은 기호에서 죽었다 — UTF-8로.
if hasattr(sys.stdout, "reconfigure") and not sys.stdout.isatty():
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")


def say(text):
    print(text, flush=True)


def find_project():
    if os.environ.get("FORGE_PROJECT"):
        return os.path.abspath(os.environ["FORGE_PROJECT"])
    here = os.path.abspath(os.getcwd())
    # 플러그인 폴더 안에서 불러도 찾게 — 이 파일 자리에서도 올라가 본다
    for start in (here, os.path.dirname(os.path.abspath(__file__))):
        d = start
        while True:
            hits = glob.glob(os.path.join(d, "*.uproject"))
            if hits:
                return hits[0]
            parent = os.path.dirname(d)
            if parent == d:
                break
            d = parent
    sys.exit("no .uproject found above this folder — run from the project or set FORGE_PROJECT")


def drives():
    if os.name != "nt":
        return ["/"]
    return [f"{d}:\\" for d in string.ascii_uppercase if os.path.exists(f"{d}:\\")]


def engine_version(project):
    try:
        with open(project, encoding="utf-8") as fh:
            return json.load(fh).get("EngineAssociation", "")
    except (OSError, ValueError):
        return ""


def registry_engines(version):
    found = []
    if os.name != "nt":
        return found
    import winreg
    for key in (rf"SOFTWARE\EpicGames\Unreal Engine\{version}", rf"SOFTWARE\WOW6432Node\EpicGames\Unreal Engine\{version}"):
        try:
            with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, key) as k:
                found.append(winreg.QueryValueEx(k, "InstalledDirectory")[0])
        except OSError:
            pass
    # 소스 빌드는 GUID로 등록된다 — 프로젝트의 EngineAssociation이 GUID면 그것만, 아니면 전부 후보
    try:
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, r"SOFTWARE\Epic Games\Unreal Engine\Builds") as k:
            i = 0
            while True:
                try:
                    name, value, _ = winreg.EnumValue(k, i)
                    if not version.startswith("{") or name == version:
                        found.append(value)
                    i += 1
                except OSError:
                    break
    except OSError:
        pass
    return found


def find_engine(project):
    version = engine_version(project)
    candidates = [os.environ.get("FORGE_UE_ROOT", "")]
    # 프로젝트와 같은 드라이브의 엔진이 먼저 — 외장 드라이브에 둘이 같이 있으면 어느 기계에서나 같은 엔진으로 빌드한다
    drive = os.path.splitdrive(project)[0]
    if drive and version and not version.startswith("{"):
        candidates.append(os.path.join(drive + "\\", "Epic Games", f"UE_{version}"))
    candidates += registry_engines(version)
    if version and not version.startswith("{"):
        for d in drives():
            candidates += [os.path.join(d, "Epic Games", f"UE_{version}"), os.path.join(d, "Program Files", "Epic Games", f"UE_{version}")]
    for root in candidates:
        if root and os.path.exists(os.path.join(root, "Engine", "Build", "BatchFiles", "Build.bat")):
            return os.path.normpath(root)
    sys.exit(f"Unreal {version or '?'} not found — set FORGE_UE_ROOT to the engine folder (the one containing Engine\\)")


def editor_running():
    if os.name != "nt":
        return False
    out = subprocess.run(["tasklist", "/FI", "IMAGENAME eq UnrealEditor.exe", "/NH"], capture_output=True, text=True, errors="replace").stdout
    return "UnrealEditor.exe" in out


def editor_flags():
    """IncrediBuild가 깔린 기계는 셰이더 컴파일을 XGE에 넘겼다가 작업을 안 띄워 에디터가 프레임 0에서 영원히 멈춘다 — 끈다."""
    if os.name == "nt":
        for d in drives():
            if os.path.exists(os.path.join(d, "Program Files (x86)", "IncrediBuild")):
                return ["-noxgeshadercompile"]
    return []


def editor_exe(engine, headless=False):
    return os.path.join(engine, "Engine", "Binaries", "Win64", "UnrealEditor-Cmd.exe" if headless else "UnrealEditor.exe")


def request_file(project):
    """설정(`[/Script/ForgeEditor.ForgeSettings] RequestFile`)을 읽는다 — 기본 `Saved/ForgeRequest.txt`."""
    ini = os.path.join(os.path.dirname(project), "Config", "DefaultEditor.ini")
    rel = "Saved/ForgeRequest.txt"
    if os.path.exists(ini):
        section = False
        for line in open(ini, encoding="utf-8", errors="replace"):
            s = line.strip()
            if s.startswith("["):
                section = s == "[/Script/ForgeEditor.ForgeSettings]"
            elif section and s.startswith("RequestFile="):
                rel = s.split("=", 1)[1].strip()
    return os.path.join(os.path.dirname(project), rel)


# ---------------------------------------------------------------------------------------------------------- 명령
def cmd_env(project, _):
    engine = find_engine(project)
    say(f"project  {project}")
    say(f"engine   {engine}  (EngineAssociation {engine_version(project) or '?'})")
    say(f"editor   {'RUNNING — build and run will be blocked' if editor_running() else 'not running'}")
    say(f"request  {request_file(project)}")


def cmd_build(project, args):
    engine = find_engine(project)
    if editor_running():
        say("editor is running — Live Coding blocks the build (close it, or press Ctrl+Alt+F11 inside the editor)")
    name = os.path.splitext(os.path.basename(project))[0]
    bat = os.path.join(engine, "Engine", "Build", "BatchFiles", "Build.bat")
    cmd = [bat, f"{name}Editor", "Win64", "Development", f"-project={project}", "-waitmutex"]
    start = time.time()
    if "--clean" in args:
        # UBT `-clean`은 지우기만 한다(짓지 않는다) — 지운 뒤 한 번 더 짓는다.
        subprocess.run(cmd + ["-clean"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    proc = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace")
    errors = 0
    for line in proc.stdout:
        low = line.lower()
        # `Unable to build while Live Coding is active`에는 "error"가 없다 — 따로 건진다.
        if "error" in low or "warning c" in low or "live coding" in low or "total execution time" in low or "target is up to date" in low:
            say(line.rstrip())
            errors += 1 if (": error" in low or "error c" in low or "error:" in low) else 0
    proc.wait()
    say(f"build {'OK' if proc.returncode == 0 else 'FAILED'} ({time.time() - start:.0f}s, {errors} error lines)")
    sys.exit(proc.returncode)


def cmd_run(project, args):
    engine = find_engine(project)
    wait = 25
    stay = "--stay" in args
    commands = []
    i = 0
    while i < len(args):
        a = args[i]
        if a == "--wait":
            wait = int(args[i + 1])
            i += 1
        elif a == "--file":
            commands += [l.rstrip("\n") for l in open(args[i + 1], encoding="utf-8") if l.strip()]
            i += 1
        elif a != "--stay":
            commands.append(a)
        i += 1
    if not commands:
        sys.exit('run "<console command>" [...]')
    req = request_file(project)
    os.makedirs(os.path.dirname(req), exist_ok=True)
    log = os.path.join(os.path.dirname(project), "Saved", "Forge", "request.log")
    if os.path.exists(log):
        os.remove(log)
    # BOM 없이 — PowerShell `Set-Content`가 붙인 BOM 때문에 첫 줄이 명령으로 안 읽힌 적이 있다.
    with open(req, "w", encoding="utf-8", newline="\n") as fh:
        fh.write(f"wait {wait}\n" + "\n".join(commands) + ("\nstay\n" if stay else "\n"))
    say(f"request → {req} ({len(commands)} commands); starting editor …")
    proc = subprocess.Popen([editor_exe(engine), project, "-unattended", "-nosplash", "-nopause"] + editor_flags())
    if stay:
        say("editor left open (--stay)")
        return
    try:
        proc.wait(timeout=wait + 60 * 15)
    except subprocess.TimeoutExpired:
        # 에디터가 애셋 검증 창 등으로 안 닫히면 — 우리가 띄운 것만 끈다
        proc.kill()
        say("editor did not close in time — killed the instance this script started")
    if os.path.exists(log):
        say(open(log, encoding="utf-8", errors="replace").read())
    else:
        say(f"no {log} — did the editor reach the request (see Saved/Logs)?")


def cmd_py(project, args):
    if not args:
        sys.exit("py <script.py> [args…]")
    engine = find_engine(project)
    line = " ".join([os.path.abspath(args[0]).replace("\\", "/")] + args[1:])
    # 인자를 따옴표로 한 번 더 싸면 조용히 아무것도 안 돈다 — 스크립트 경로와 인자를 공백으로 이어 한 값으로.
    cmd = [editor_exe(engine, True), project, "-run=pythonscript", f"-script={line}", "-unattended", "-nosplash", "-nullrhi"]
    proc = subprocess.run(cmd, capture_output=True, text=True, errors="replace")
    for out in (proc.stdout or "").splitlines():
        if "LogPython" in out or "Error" in out:
            say(out)
    sys.exit(proc.returncode)


COMMANDS = {"env": cmd_env, "build": cmd_build, "run": cmd_run, "py": cmd_py}

if __name__ == "__main__":
    if len(sys.argv) < 2 or sys.argv[1] not in COMMANDS:
        say(__doc__)
        sys.exit(1)
    COMMANDS[sys.argv[1]](find_project(), sys.argv[2:])
