"""
**forge.py — drive an Unreal project from the command line** (for you, CI, or an AI agent such as Claude Code).

    python Plugins/Forge/Tools/forge.py env                       what was found (engine, project, editor running?)
    python Plugins/Forge/Tools/forge.py build [--clean]           build <Project>Editor, print only errors / warnings
    python Plugins/Forge/Tools/forge.py run "<cmd>" ["<cmd>" …]    start the editor, run console commands (Forge.* · WB.* · LB.* · py …),
                                                                   print Saved/Forge/request.log, close it   [--wait N] [--stay]
    python Plugins/Forge/Tools/forge.py run --file cmds.txt       same, commands from a file (one per line, `;` comments)
    python Plugins/Forge/Tools/forge.py py <script.py> [args…]    editor Python, headless (-run=pythonscript)

  UI Live (needs the ForgeUILive module — Development builds only):
    python Plugins/Forge/Tools/forge.py uilive WBP_X [--map URL] [--res 1920x1080] [--live] [--raw]
                                                                   start a game, open the widget; save Config/UI/<parent>.layout → the
                                                                   widget is rebuilt in ~0.1 s. `uilive shot [name] [--res a,b]` · reload ·
                                                                   close · res WxH · exec "<cmd>" · status · stop
    python Plugins/Forge/Tools/forge.py uibake WBP_X [--overwrite] bake the specs into the WBP assets (hand-edited WBPs are refused)
    python Plugins/Forge/Tools/forge.py guard status|mark|unmark|accept [WBP…]   the hand-edited guard (forge_guard.py)

  Level Builder:
    python Plugins/Forge/Tools/forge.py level plot|gaps|fill-cover|forests|fields|roads <spec> [opts]   engine-free spec tools
    python Plugins/Forge/Tools/forge.py level make|rebake|move|remove <spec|map> [opts]                bake specs into maps (headless editor)

Standard library only (Python 3.8+). Finds things instead of hard-coding paths — the same command works on every machine:
engine = `FORGE_UE_ROOT` → the `.uproject` EngineAssociation in the registry (launcher installs + source builds) → common folders on
every drive; project = nearest `*.uproject` above the current folder (or `FORGE_PROJECT`).
"""
import glob
import json
import os
import re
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
    # 떠 있는 uilive 엔진이 DLL을 쥐면 링크가 실패한다 — 비켜 달라고 표시하고(감시가 엔진을 내렸다가 빌드 뒤 다시 띄운다) 내려갈 때까지 기다린다
    live = UILive(UILiveHost(project))
    marker = live.path("build_wait")
    if live.state()[0]:
        open(marker, "w").close()
        t0 = time.time()
        while live.state()[0] and time.time() - t0 < 60:
            time.sleep(0.5)
    errors = 0
    try:
        proc = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace")
        for line in proc.stdout:
            low = line.lower()
            # `Unable to build while Live Coding is active`에는 "error"가 없다 — 따로 건진다.
            if "error" in low or "warning c" in low or "live coding" in low or "total execution time" in low or "target is up to date" in low:
                say(line.rstrip())
                errors += 1 if (": error" in low or "error c" in low or "error:" in low) else 0
        proc.wait()
    finally:
        _remove(marker)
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


# ========================================================================================================== UI Live · bake
# 명세(`Config/UI/<C++ 부모>.layout`)를 저장하면 떠 있는 게임의 그 위젯이 0.1초 안에 다시 짜인다(엔진 모듈 `ForgeUILive`). 예전 한 바퀴
# (명세 → 헤드리스로 WBP 다시 입힘 84초 → 게임 새로 띄움 1 ~ 3분 → 사진)를 고칠 때마다 돌던 것을 없앤다. 다 고친 뒤 `uibake`가 한 번 굽는다.
#   - 감시(`uilive --serve`, 뒤에서 도는 파이썬)가 엔진을 지킨다 → 빌드가 기다리면(`build_waiting`) 엔진을 내리고 빌드 뒤 다시 띄워 같은 창을 연다
#   - 부탁이 `FORGE_UILIVE_IDLE_MIN`(기본 20)분 없으면 내린다. 에디터에서 그 WBP를 저장하면(.uasset 시각) 다시 띄운다(떠 있는 엔진은 에셋을 다시 못 읽는다)
# 프로젝트마다 다른 것(빌드 차례 · 띄우는 플래그 · 이름 줄임 · 굽는 스크립트)은 `UILiveHost`를 물려받아 바꾼다 — CombatBox `Tools/cb.py`가 그 예다.

def pid_alive(pid):
    if pid <= 0:
        return False
    if os.name == "nt":
        import ctypes
        handle = ctypes.windll.kernel32.OpenProcess(0x1000, False, pid)  # PROCESS_QUERY_LIMITED_INFORMATION
        if not handle:
            return False
        code = ctypes.c_ulong()
        ctypes.windll.kernel32.GetExitCodeProcess(handle, ctypes.byref(code))
        ctypes.windll.kernel32.CloseHandle(handle)
        return code.value == 259  # STILL_ACTIVE
    try:
        os.kill(pid, 0)
        return True
    except OSError:
        return False


def _remove(path):
    try:
        os.remove(path)
    except OSError:
        pass


class UILiveHost:
    """What a project wrapper may override. The defaults work in any project with the Forge plugin."""

    tag = "[uilive]"
    bake_tag = "[uibake]"

    def __init__(self, project):
        self.project = project
        self.root = os.path.dirname(project)
        self.dir = os.path.join(self.root, "Saved", "Forge", "UILive")
        self.default_map = "/Engine/Maps/Entry"
        self.idle_min = float(os.environ.get("FORGE_UILIVE_IDLE_MIN", "20"))
        self.prog = "python Plugins/Forge/Tools/forge.py"
        self.cmdline_flag = "-ForgeUILive="

    # ---- 이름 · 자리
    def names(self, raw):
        """`KillBanner` · `WBP_KillBanner` → `WBP_KillBanner` (comma lists allowed)"""
        out = []
        for n in raw:
            out += [p.strip() if p.strip().startswith("WBP_") else "WBP_" + p.strip() for p in n.split(",") if p.strip()]
        return out

    def guard(self):
        sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
        import forge_guard
        return forge_guard

    def uasset_for(self, name, asset=None):
        """`/Game/UI/WBP_X` → `<Project>/Content/UI/WBP_X.uasset` (falls back to the guard's search)."""
        if asset and asset.startswith("/Game/"):
            return os.path.join(self.root, "Content", *asset[len("/Game/"):].split("/")) + ".uasset"
        return self.guard().uasset(name)

    # ---- 차례(혼자 쓰는 프로젝트는 할 일 없음)
    def acquire_slot(self, url):
        return None

    def release_slot(self, token):
        pass

    def build_waiting(self):
        """`forge.py build` leaves this marker while it waits for the live engine to go away."""
        return os.path.exists(os.path.join(self.dir, "build_wait"))

    def pid_alive(self, pid):
        return pid_alive(pid)

    # ---- 엔진 띄우기
    def serve_cmd(self, url, flags):
        return [sys.executable, "-u", os.path.abspath(__file__), "uilive", "--serve", url] + flags

    def engine_cmd(self, url, flags):
        res = next((f for f in flags if f.startswith("--res=")), "--res=1920x1080")[6:].split("x")
        cmd = [editor_exe(find_engine(self.project)), self.project, url, "-game", "-windowed", f"-ResX={res[0]}", f"-ResY={res[1]}", "-nomovie",
               "-log", "-unattended", "-nosplash", "-nopause", f"{self.cmdline_flag}{self.dir}", f"-abslog={os.path.join(self.dir, 'engine.log')}"]
        if "--full" not in flags:
            # 배치를 보는 데 GI · 반사 · 큰 그림자는 필요 없다(메모리 · 열만 든다) — 겉모습을 볼 때는 --full
            cmd.append("-dpcvars=r.DynamicGlobalIlluminationMethod=0,r.ReflectionMethod=0,r.Shadow.MaxResolution=1024")
        if "--window" not in flags and "--show" not in flags:
            cmd.append("-RenderOffscreen")  # 창 없이 그린다(사진은 된다) — 하던 일의 포커스를 안 뺏는다
        if "--sound" not in flags:
            cmd.append("-nosound")
        return cmd + editor_flags()

    def popen_kwargs(self, flags):
        if os.name != "nt":
            return {}
        info = subprocess.STARTUPINFO()
        info.dwFlags |= subprocess.STARTF_USESHOWWINDOW
        info.wShowWindow = 4 if "--show" in flags else 7  # 보이되 포커스 안 뺏음 · 최소화
        return {"creationflags": 0x00004000, "startupinfo": info}  # BELOW_NORMAL — 하던 일이 먼저

    # ---- 굽기
    def bake(self, names):
        """Bake specs into the WBP assets: a headless editor runs `WB.Use <WBP>` · `WB.Layout` · `WB.Compile` · `WB.Save`.
        Returns (ok, log text). Projects with their own bake script override this."""
        os.makedirs(os.path.join(self.root, "Saved", "Forge", "UIBake"), exist_ok=True)
        script = os.path.join(self.root, "Saved", "Forge", "UIBake", "bake.py")
        with open(script, "w", encoding="utf-8") as fh:
            fh.write("import unreal\n")
            fh.write(f"for name in {names!r}:\n")
            fh.write("    for line in (f'WB.Use {name}', 'WB.Layout', 'WB.Compile', 'WB.Save'):\n")
            fh.write("        unreal.SystemLibrary.execute_console_command(None, line)\n")
        engine = find_engine(self.project)
        cmd = [editor_exe(engine, True), self.project, "-run=pythonscript", f"-script={script.replace(os.sep, '/')}", "-unattended", "-nosplash", "-nullrhi"]
        proc = subprocess.run(cmd + editor_flags(), capture_output=True, text=True, encoding="utf-8", errors="replace")
        return proc.returncode == 0, proc.stdout or ""


class UILive:
    """The client side of `-ForgeUILive=<dir>`: command file in, `ack_<id>.txt` · `events.txt` out."""

    def __init__(self, host):
        self.host = host
        self.dir = host.dir

    def path(self, name):
        return os.path.join(self.dir, name)

    def state(self):
        """(engine pid, state) — `starting` · `ready <map>`. Down → (0, 'down')"""
        try:
            parts = open(self.path("state.txt"), encoding="utf-8", errors="replace").read().split(None, 1)
            pid, state = int(parts[0]), (parts[1].strip() if len(parts) > 1 else "")
        except (OSError, ValueError, IndexError):
            return 0, "down"
        return (pid, state) if self.host.pid_alive(pid) else (0, "down")

    def events_since(self, offset):
        try:
            with open(self.path("events.txt"), encoding="utf-8", errors="replace") as f:
                f.seek(offset)
                return f.read(), f.tell()
        except OSError:
            return "", offset

    def events_size(self):
        try:
            return os.path.getsize(self.path("events.txt"))
        except OSError:
            return 0

    def send(self, lines, timeout=20.0):
        """Send command lines, wait for the engine's ack. Returns the event lines the engine wrote meanwhile (None = no answer)."""
        os.makedirs(self.dir, exist_ok=True)
        cmd = self.path("cmd.txt")
        t0 = time.time()
        while os.path.exists(cmd) and time.time() - t0 < timeout:
            time.sleep(0.05)  # 앞 명령을 엔진이 아직 안 읽었다
        rid = f"{os.getpid()}_{int(time.time() * 1000)}"
        start = self.events_size()
        tmp = self.path("cmd.tmp")
        with open(tmp, "w", encoding="utf-8") as f:
            f.write("\n".join([f"id={rid}"] + lines) + "\n")
        os.replace(tmp, cmd)  # 엔진이 반쯤 쓴 파일을 읽지 않게 — 다 쓴 뒤 이름을 바꾼다
        ack = self.path(f"ack_{rid}.txt")
        while not os.path.exists(ack):
            if time.time() - t0 > timeout or not self.state()[0]:
                return None
            time.sleep(0.05)
        _remove(ack)
        open(self.path("last_use"), "w").close()
        return self.events_since(start)[0]

    def start(self, url, flags):
        """Start the supervisor in the background and wait until the engine has loaded the map."""
        os.makedirs(self.dir, exist_ok=True)
        for name in ("state.txt", "quit.txt", "cmd.txt"):
            _remove(self.path(name))
        log = open(self.path("supervisor.log"), "a", encoding="utf-8")
        cmd = self.host.serve_cmd(url, flags)
        kw = {"creationflags": 0x00000008 | 0x00000200} if os.name == "nt" else {}  # DETACHED · NEW_PROCESS_GROUP
        try:
            # 작업 묶음 밖으로 — 부른 셸이 끝나도 감시 · 엔진이 남게
            subprocess.Popen(cmd, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, cwd=self.host.root,
                             **({"creationflags": kw["creationflags"] | 0x01000000} if kw else {}))
        except OSError:
            subprocess.Popen(cmd, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, cwd=self.host.root, **kw)
        t0, last_say = time.time(), 0.0
        while time.time() - t0 < 600:
            _, state = self.state()
            if state.startswith("ready"):
                return time.time() - t0
            if time.time() - t0 - last_say >= 30:
                say(f"{self.host.tag} waiting for the engine ({time.time() - t0:.0f}s — slot · start · map load) {state}")
                last_say = time.time() - t0
            time.sleep(0.5)
        return None

    def serve(self, url, flags):
        """The background supervisor: holds the engine until stop · build · idle · engine exit."""
        host = self.host
        os.makedirs(self.dir, exist_ok=True)
        slot, proc = None, None
        try:
            slot = host.acquire_slot(url)
            cmd = host.engine_cmd(url, flags)
            open(self.path("last_use"), "w").close()
            restarts = 0
            while True:
                say(f"{host.tag} engine up: {url}")
                proc = subprocess.Popen(cmd, **host.popen_kwargs(flags))
                opened, assets, wbp_times, why = [], {}, {}, None
                while proc.poll() is None:
                    time.sleep(1.0)
                    if os.path.exists(self.path("quit.txt")):
                        why = "stop (uilive stop)"
                    elif host.build_waiting():
                        why = "restart-build a build is waiting — engine down, back after the build with the same widgets"
                    else:
                        try:
                            idle = time.time() - max(os.path.getmtime(self.path("last_use")), os.path.getmtime(self.path("events.txt")))
                        except OSError:
                            idle = 0
                        if idle > host.idle_min * 60:
                            why = f"idle {host.idle_min:.0f} min"
                    if why is None:
                        # 연 위젯의 WBP를 에디터에서 저장했나 — 떠 있는 엔진은 에셋을 다시 못 읽어 다시 띄운다
                        try:
                            events = open(self.path("events.txt"), encoding="utf-8", errors="replace").read()
                        except OSError:
                            events = ""
                        for m in re.finditer(r"open (\w+?)(?:_C)? ok(?: live=\d)?(?: asset=(\S+))?", events):
                            if m.group(1) not in opened:
                                opened.append(m.group(1))
                            if m.group(2):
                                assets[m.group(1)] = m.group(2)
                        for name in opened:
                            path = host.uasset_for(name, assets.get(name))
                            t = os.path.getmtime(path) if os.path.exists(path) else 0
                            if name in wbp_times and t > wbp_times[name] + 0.5:
                                why = f"restart {name}.uasset saved — restarting to reopen it"
                            wbp_times.setdefault(name, t)
                    if why:
                        break
                if proc.poll() is None:
                    say(f"{host.tag} engine down — {why}")
                    proc.terminate()
                    try:
                        proc.wait(15)
                    except subprocess.TimeoutExpired:
                        proc.kill()
                else:
                    say(f"{host.tag} engine exited (code {proc.returncode})")
                if not (why or "").startswith("restart") or restarts >= 20:
                    break
                restarts += 1
                if why.startswith("restart-build"):
                    # 빌드가 DLL을 덮게 자리를 놓고, 빌드 뒤 차례를 다시 잡는다(새 DLL을 읽은 엔진이 뜬다)
                    host.release_slot(slot)
                    slot = None
                    _remove(self.path("state.txt"))
                    time.sleep(10)
                    while host.build_waiting():
                        time.sleep(1.0)
                    slot = host.acquire_slot(url)
                for name in ("state.txt", "cmd.txt"):
                    _remove(self.path(name))
                # 다시 띄운 엔진에 같은 창을 연다(엔진은 ready를 적기 전에는 명령 파일을 안 읽는다)
                with open(self.path("cmd.txt"), "w", encoding="utf-8") as f:
                    f.write("\n".join(["id=restart"] + [f"open {n}" for n in opened]) + "\n")
        finally:
            if proc and proc.poll() is None:
                proc.kill()
            try:
                with open(self.path("state.txt"), "w", encoding="utf-8") as f:
                    f.write("0 down")
            except OSError:
                pass
            host.release_slot(slot)

    def shot(self, name, resolutions):
        """One screenshot per resolution → `Saved/UILive/<name>[_<res>].png`. The engine waits until the resolution really changed."""
        out = []
        for res in resolutions or [None]:
            tag = f"{name}_{res}" if res else name
            path = os.path.join(self.host.root, "Saved", "UILive", tag + ".png")
            lines = ([f"res {res}"] if res else []) + [f"shot {tag}"]
            t0 = time.time()
            if self.send(lines) is None:
                say(f"{self.host.tag} the engine did not answer")
                break
            while time.time() - t0 < 15 and not (os.path.exists(path) and os.path.getmtime(path) >= t0 - 1):
                time.sleep(0.1)
            time.sleep(0.2)
            if os.path.exists(path):
                out.append(path)
                say(f"{self.host.tag} shot {path} ({time.time() - t0:.1f}s)")
            else:
                say(f"{self.host.tag} no picture: {path}")
        return out

    def stop(self, wait=0):
        if os.path.isdir(self.dir):
            open(self.path("quit.txt"), "w").close()
        t0 = time.time()
        while wait and self.state()[0] and time.time() - t0 < wait:
            time.sleep(0.5)


def run_uilive(host, args):
    """
    `uilive <WBP…> [--map URL] [--res 1920x1080] [--full] [--live] [--raw] [--window|--show] [--sound]` — start the engine (or use the one up)
    and open the widgets. Then **save `Config/UI/<C++ parent>.layout` and the screen changes within ~0.1 s** (the WBP asset is not touched).
    `--live` = the instance the game already shows (HUD) · `--raw` = open the WBP as baked (compare a bake with the preview).
    `uilive shot [name] [--res 1920x1080,2560x1600]` (→ Saved/UILive/) · `uilive reload|close [WBP]` · `uilive res 2560x1600` ·
    `uilive exec "<console command>"` · `uilive status` · `uilive stop`. Done editing → `uibake <WBP…>`.
    """
    live = UILive(host)

    def opt(name, default=None):
        return args[args.index(name) + 1] if name in args and args.index(name) + 1 < len(args) else default

    if args and args[0] == "--serve":
        return live.serve(args[1], args[2:])
    verb = args[0] if args else "status"
    if verb == "status":
        pid, state = live.state()
        say(f"{host.tag} engine {pid or 'none'} · {state}")
        if pid:
            live.send(["list"])
            say(live.events_since(max(0, live.events_size() - 1500))[0])
        return
    if verb == "stop":
        live.stop()
        say(f"{host.tag} asked the engine to stop")
        return
    if verb in ("shot", "reload", "close", "res", "exec", "list"):
        if not live.state()[0]:
            say(f"{host.tag} no engine up — first `{host.prog} uilive WBP_Name`")
            sys.exit(1)
        if verb == "shot":
            name = next((a for a in args[1:] if not a.startswith("--") and a != opt("--res")), time.strftime("uilive_%H%M%S"))
            live.shot(name, [r for r in (opt("--res") or "").split(",") if "x" in r])
            return
        line = " ".join(args[1:]) if verb == "exec" else " ".join(args)
        events = live.send([line])
        say(events.rstrip() if events else f"{host.tag} the engine did not answer")
        return

    valued = {"--map", "--res"}
    names = host.names([a for i, a in enumerate(args) if not a.startswith("--") and (i == 0 or args[i - 1] not in valued)])
    if not names:
        sys.exit(run_uilive.__doc__)
    guard = host.guard()
    for n in names:
        if n in guard.hand_list():
            say(f"{host.tag} {n}: hand-edited WBP (the asset is the source of truth) — the spec preview works, but uibake will not bake it")
    t0 = time.time()
    if not live.state()[0]:
        url = opt("--map") or host.default_map
        flags = [f for f in args if f in ("--full", "--window", "--show", "--sound")]
        if opt("--res"):
            flags.append("--res=" + opt("--res"))
        waited = live.start(url, flags)
        if waited is None:
            say(f"{host.tag} the engine did not come up — {live.path('supervisor.log')} · engine.log")
            sys.exit(1)
        say(f"{host.tag} engine ready {waited:.0f}s")
    events = live.send([f"open {n}" + (" live" if "--live" in args else "") + (" raw" if "--raw" in args else "") for n in names], timeout=60)
    say((events or f"{host.tag} the engine did not answer").rstrip())
    say(f"{host.tag} ready in {time.time() - t0:.1f}s. Save Config/UI/*.layout and the screen changes — picture `{host.prog} uilive shot`, "
        f"bake `{host.prog} uibake {' '.join(names)}`")


def run_uibake(host, args):
    """
    `uibake <WBP…> [--overwrite]` — bake the specs into the WBP assets (one headless editor run). **Hand-edited WBPs are never baked**
    (forge_guard.py: listed in the hand-edited file · saved in the editor after the last bake · no bake record). `--overwrite` once you checked.
    A running uilive engine is stopped first (an engine holding the .uasset made the save fail silently).
    """
    names = host.names([a for a in args if not a.startswith("--")])
    if not names:
        sys.exit(run_uibake.__doc__)
    guard = host.guard()
    blocked = {n: guard.reason(n) for n in names}
    blocked = {n: r for n, r in blocked.items() if r and (n in guard.hand_list() or "--overwrite" not in args)}
    for n, r in blocked.items():
        say(f"{host.bake_tag} {n} not baked — {r}")
    todo = [n for n in names if n not in blocked]
    if not todo:
        sys.exit(1)
    live = UILive(host)
    if live.state()[0]:
        say(f"{host.bake_tag} stopping the uilive engine (it holds the .uasset — the save would fail)")
        live.stop(wait=30)
    t0 = time.time()
    before = {n: os.path.getmtime(guard.uasset(n)) if os.path.exists(guard.uasset(n)) else 0 for n in todo}
    _, log = host.bake(todo)
    ok = [n for n in todo if os.path.exists(guard.uasset(n)) and os.path.getmtime(guard.uasset(n)) > before[n]]
    for n in ok:
        guard.record(n, "uibake")
    bad = [n for n in todo if n not in ok]
    say(f"{host.bake_tag} baked {' '.join(ok) or 'nothing'} ({time.time() - t0:.0f}s)" + (f" · FAILED {' '.join(bad)}" if bad else ""))
    if bad:
        say((log or "")[-2000:])
        sys.exit(1)
    say(f"{host.bake_tag} see the baked asset: {host.prog} uilive {' '.join(ok)} --raw  (a running engine cannot reload a WBP — this starts a fresh one)")


def contact_sheet(shots, rows, columns, out_path, cell_w=960):
    """Pictures `shots[(row, column)]` on one sheet (rows × columns, labelled). Needs Pillow — without it returns None (the pictures stay)."""
    try:
        from PIL import Image, ImageDraw
    except ImportError:
        say("  (no Pillow — pictures not joined into one sheet: pip install pillow)")
        return None
    grid = []
    for row in rows:
        cells = []
        for col in columns:
            path = shots.get((row, col))
            img = Image.open(path).convert("RGB") if path else Image.new("RGB", (cell_w, 540), (60, 0, 0))
            cells.append(img.resize((cell_w, round(img.height * cell_w / img.width))))
        grid.append(cells)
    label_h = 28
    sheet = Image.new("RGB", (cell_w * len(columns), sum(max(c.height for c in r) + label_h for r in grid)), (20, 20, 20))
    draw = ImageDraw.Draw(sheet)
    y = 0
    for row, cells in zip(rows, grid):
        for i, (col, cell) in enumerate(zip(columns, cells)):
            draw.text((i * cell_w + 8, y + 7), f"{row}  {col}" + ("" if shots.get((row, col)) else "  — no picture"), fill=(255, 220, 120))
            sheet.paste(cell, (i * cell_w, y + label_h))
        y += max(c.height for c in cells) + label_h
    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    sheet.save(out_path)
    return out_path


def cmd_uilive(project, args):
    run_uilive(UILiveHost(project), args)


def cmd_uibake(project, args):
    run_uibake(UILiveHost(project), args)


def cmd_guard(project, args):
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import forge_guard
    forge_guard.configure(root=os.path.dirname(project), cli=f"python {os.path.relpath(os.path.abspath(__file__), os.path.dirname(project))} guard")
    sys.exit(forge_guard.main(args))


# ========================================================================================================== Level Builder 도구
# 엔진 없이 스펙(`Config/Levels/*.lvl`)을 읽고 쓰는 도구(`Tools/Levels/`)와, 에디터에서 맵을 굳히는 도구(`Tools/Editor/forge_levels.py`)를 한 입구로.
LEVEL_TOOLS = {
    "plot": "plot_spec.py",              # 위에서 본 배치도 PNG(matplotlib)
    "gaps": "cover_gaps.py",             # 거점 사이 step m마다 reach m 안에 엄폐가 있나
    "fill-cover": "fill_field_cover.py",  # 빈 점에 엄폐 무리(땅을 안 누르는 소품 · 작은 숲)
    "forests": "fill_forests.py",        # 빈 들판에 간격이 제각각인 숲
    "fields": "field_network.py",        # 싸움 띠를 밭둑 그물(산울타리 · 돌담 · 흙길 칠)로
    "roads": "dirt_roads_to_paint.py",   # 흙길 부품 → 땅 칠(Patch road=dirt)
}
LEVEL_EDITOR = ("make", "rebake", "move", "remove")


def cmd_level(project, args):
    """
    `level <verb> …` — Level Builder helpers.
      engine-free:  plot <spec…> · gaps <spec> [--reach=60 --step=300] · fill-cover <spec> · forests <spec> [--cell=450 --keep=0.7 --dry] ·
                    fields <spec> [--band=160 --field=120 --walls --style=hedge|stone|sand --dry] · roads <spec…> [--dry]
      editor:       make <spec…> [--force|--backup] [--dest=/Game/Levels] · rebake <map…> [--check] [--old=<folder>] ·
                    move <map> <class word> <x m> <y m> … · remove <map> <class word> …        (headless editor, one run)
    Prop names the generators write come from `Config/Levels/LevelTools.json` (see Tools/Levels/lvl_project.py).
    """
    if not args or (args[0] not in LEVEL_TOOLS and args[0] not in LEVEL_EDITOR):
        sys.exit(cmd_level.__doc__)
    here = os.path.dirname(os.path.abspath(__file__))
    env = dict(os.environ, FORGE_PROJECT=project)
    if args[0] in LEVEL_TOOLS:
        sys.exit(subprocess.run([sys.executable, os.path.join(here, "Levels", LEVEL_TOOLS[args[0]])] + args[1:], env=env).returncode)
    script = os.path.join(here, "Editor", "forge_levels.py").replace("\\", "/")
    engine = find_engine(project)
    cmd = [editor_exe(engine, True), project, "-run=pythonscript", f"-script={' '.join([script] + args)}", "-unattended", "-nosplash", "-nullrhi"]
    # 헤드리스 에디터는 파이프로 나갈 때 시스템 코드 페이지로 쓴다(UTF-8로 읽으면 한글이 ?로) — 기본 인코딩으로 읽는다
    proc = subprocess.run(cmd + editor_flags(), capture_output=True, text=True, errors="replace")
    seen = set()
    for out in (proc.stdout or "").splitlines():
        line = out.split("LogPython: ")[-1]
        # 줄마다 두 번 나온다(로그 + 콘솔 메아리) — 한 번만
        if ("[ForgeLevels]" in out or ("Error: " in out and "LogPython" in out)) and line not in seen:
            seen.add(line)
            say(line)
    # 엔진의 종료 코드는 상관없는 오류 줄(플러그인 경고 등)로도 1이 된다 — 판정은 위 줄로
    sys.exit(0 if proc.stdout else 1)


COMMANDS = {"env": cmd_env, "build": cmd_build, "run": cmd_run, "py": cmd_py, "uilive": cmd_uilive, "uibake": cmd_uibake, "guard": cmd_guard,
            "level": cmd_level}

if __name__ == "__main__":
    if len(sys.argv) < 2 or sys.argv[1] not in COMMANDS:
        say(__doc__)
        sys.exit(1)
    COMMANDS[sys.argv[1]](find_project(), sys.argv[2:])
