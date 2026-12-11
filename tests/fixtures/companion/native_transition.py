#!/usr/bin/env python3
"""One owned desktop/direct/Web GPU transition; never uses the installed player."""
import argparse, hashlib, json, os, shutil, signal, subprocess, sys, tempfile, threading, time
from pathlib import Path
from http.server import ThreadingHTTPServer
ROOT=Path(__file__).resolve().parents[3]
parser=argparse.ArgumentParser()
parser.add_argument("--output", type=Path, required=True)
parser.add_argument("--build-dir", type=Path, required=True)
parser.add_argument("--gpu-store", type=Path, required=True)
parser.add_argument("--chrome", type=Path, required=True)
parser.add_argument("--media", type=Path, help="Optional 45-second 640x480/24 fps H264/AAC source")
parser.add_argument("--openbox", type=Path, default=shutil.which("openbox"))
parser.add_argument("--openbox-library-path", type=Path)
parser.add_argument("--openbox-data-path", type=Path)
parser.add_argument("--inside", action="store_true", help=argparse.SUPPRESS)
args=parser.parse_args()
output=args.output.resolve()
build=args.build_dir.resolve()
store=args.gpu_store.absolute() # Preserve path redirection for the fixture's ownership guard.
chrome=args.chrome.resolve()
if sys.platform != "linux": parser.error("Native desktop transition supervision currently requires Linux /proc and Xvfb")
for dependency in ("xvfb-run", "dbus-run-session", "ffmpeg", "ffprobe", "node"):
    if not shutil.which(dependency): parser.error("Missing fixture dependency: " + dependency)
if not args.openbox or not args.openbox.is_file(): parser.error("Install Openbox or pass --openbox")
if not chrome.is_file(): parser.error("--chrome must name an installed browser executable")
if not (build/"companion_browser_fixture").is_file(): parser.error("Build companion_browser_fixture first")
if args.media and not args.media.is_file(): parser.error("--media must name an existing source")
os.umask(0o077)
def proc_rows():
    rows={}
    for file in Path("/proc").glob("[0-9]*/stat"):
        try:
            value=file.read_text(); f=value[value.rfind(")")+2:].split(); pid=int(file.parent.name)
            try: executable=os.readlink(file.parent/"exe")
            except OSError: executable=""
            rows[pid]={"pid":pid,"parent":int(f[1]),"group":int(f[2]),"state":f[0],"start":f[19],"executable":executable}
        except (OSError,ValueError,IndexError): pass
    return rows
def live(known):
    return [r for pid,r in proc_rows().items() if pid in known and r["start"]==known[pid]["start"] and r["state"] not in ("Z","X")]
def stop(known):
    signals=[]
    for sig in (signal.SIGTERM,signal.SIGKILL):
        for row in live(known):
            try:
                fd=os.pidfd_open(row["pid"])
                try:
                    now=proc_rows().get(row["pid"])
                    if now and now["start"]==row["start"]:
                        signal.pidfd_send_signal(fd,sig)
                        signals.append({**now,"signal":int(sig)})
                finally: os.close(fd)
            except ProcessLookupError: pass
        end=time.monotonic()+2
        while live(known) and time.monotonic()<end: time.sleep(.1)
    return signals
def digest(file):
    h=hashlib.sha256()
    with Path(file).open("rb") as stream:
        for data in iter(lambda:stream.read(1024*1024),b""):h.update(data)
    return h.hexdigest()
if not args.inside:
    if output.exists(): raise SystemExit("Refusing to reuse transition output")
    output.mkdir(parents=True)
    environment=dict(os.environ)
    # Chromium's Unix SingletonSocket cannot fit beneath a long source-tree
    # TMPDIR. Only the browser gets this fresh 0700 short directory; Qt/HLS and
    # all durable evidence remain beneath the caller's owned output directory.
    browser_tmp=tempfile.mkdtemp(prefix="mikai-native-browser-",dir="/tmp")
    environment["MIKAI_FIXTURE_BROWSER_TMPDIR"]=browser_tmp
    for key in ("LD_PRELOAD","LD_LIBRARY_PATH","QT_PLUGIN_PATH","QT_QPA_PLATFORM_PLUGIN_PATH",
                "QT_QPA_PLATFORMTHEME","QML_IMPORT_PATH","QML2_IMPORT_PATH","QT_QUICK_BACKEND",
                "MIKAI_NATIVE_ROOT","MIKAI_MPV_MODULE","MIKAI_PROBE_BUNDLE","AJI_RUNTIME_STORE","AJI_RUNTIME_JSON",
                "APPIMAGE","APPDIR","MIKAI_API_KEY","MIKAI_API_KEY_FILE"):
        environment.pop(key,None)
    environment.update(QT_QPA_PLATFORM="xcb",QSG_RHI_BACKEND="opengl",LIBGL_ALWAYS_SOFTWARE="1",
        QT_NO_XDG_DESKTOP_PORTAL="1",NO_AT_BRIDGE="1",GTK_USE_PORTAL="0",
        XDG_CURRENT_DESKTOP="Openbox",DESKTOP_SESSION="Openbox",LC_ALL="C.UTF-8",PYTHONUNBUFFERED="1",
        XDG_CONFIG_HOME=str(output/"config"),XDG_CONFIG_DIRS=str(output/"system-config"),
        XDG_DATA_HOME=str(output/"data"),XDG_CACHE_HOME=str(output/"cache"),TMPDIR=str(output/"tmp"))
    for name in ("config","system-config","data","cache","tmp"): (output/name).mkdir()
    source_files=["src/app/companion/"+name for name in ("app.js","app.css","index.html","tv-remote.js")]
    source_files += ["tests/fixtures/companion/CompanionBrowserFixture.cpp",
        "src/app/pages/CompanionSession.cpp", "src/app/pages/CompanionSession.hpp",
        "src/player/cast/ProgressiveEncoder.cpp", "src/player/cast/CastPreparation.cpp",
        "src/player/cast/EncoderProcess.cpp", "src/player/cast/ProcessingSelection.cpp",
        "src/player/quick/PlayerController.cpp", "src/player/quick/PlayerControllerMedia.cpp",
        "src/player/quick/PlayerControllerProcessing.cpp",
        "src/player/core/VideoSurfaceAnimeJanai.cpp", "tests/fixtures/companion/native_transition.py",
        "tests/fixtures/companion/native-transition.cjs", "tests/fixtures/companion/source_trace.py"]
    before={name:digest(ROOT/name) for name in source_files}
    binary=build/"companion_browser_fixture"
    provenance={"head":subprocess.check_output(["git","rev-parse","HEAD"],cwd=ROOT,text=True).strip(),
        "fixtureSha256":digest(binary),"sourceSha256":before,
        "proofStore":str(store),"browserTemporaryDirectory":browser_tmp,
        "physicalIPad":False,"renderer":"owned Xvfb/OpenGL; actual CUDA processing required"}
    (output/"provenance.json").write_text(json.dumps(provenance,indent=2))
    command=["dbus-run-session","--","xvfb-run","-a","-s","-screen 0 1440x1000x24 +extension GLX",
             sys.executable,str(Path(__file__).resolve()),"--inside","--output",str(output),
             "--build-dir",str(build),"--gpu-store",str(store),"--chrome",str(chrome),
             "--openbox",str(args.openbox.resolve())]
    for option,value in (("--media",args.media),("--openbox-library-path",args.openbox_library_path),
                         ("--openbox-data-path",args.openbox_data_path)):
        if value: command.extend([option,str(value.resolve())])
    known={}; timed_out=False; retirement_signals=[]
    with (output/"wrapper.log").open("w") as log:
        child=subprocess.Popen(command,cwd=ROOT,env=environment,stdout=log,stderr=subprocess.STDOUT,start_new_session=True)
        end=time.monotonic()+240
        while child.poll() is None:
            rows=proc_rows(); changed=True
            while changed:
                changed=False
                for pid,row in rows.items():
                    parent=rows.get(row["parent"])
                    known_parent=known.get(row["parent"])
                    inherited=parent is not None and known_parent is not None and parent["start"]==known_parent["start"]
                    if pid not in known and (pid==child.pid or inherited or row["group"]==child.pid):
                        known[pid]=row; changed=True
            if time.monotonic()>end:
                timed_out=True;retirement_signals.extend(stop(known));break
            time.sleep(.1)
        rc=child.wait(timeout=5)
    end=time.monotonic()+4
    while live(known) and time.monotonic()<end:time.sleep(.1)
    before_retirement=live(known)
    # The private D-Bus session can leave a desktop-service daemon after both
    # supervised app/browser launchers have exited. Retire only the identities
    # captured from this owned process tree. An app/encoder/browser survivor,
    # any forced kill, or anything surviving retirement still fails the proof.
    auxiliary_names={"xdg-desktop-portal","xdg-desktop-portal-gtk","xdg-desktop-portal-kde",
        "xdg-document-portal","xdg-permission-store","at-spi-bus-launcher","at-spi2-registryd",
        "dbus-broker","dbus-broker-launch","dconf-service","plasma_waitforname"}
    unexpected=[row for row in before_retirement if Path(row["executable"]).name not in auxiliary_names]
    if before_retirement: retirement_signals.extend(stop(known))
    remaining=live(known)
    forced=[row for row in retirement_signals if row["signal"]==int(signal.SIGKILL)]
    shutil.rmtree(browser_tmp)
    after={name:digest(ROOT/name) for name in source_files}
    verified={"exit":rc,"timedOut":timed_out,"ownedProcessCount":len(known),
              "beforeAuxiliaryRetirement":before_retirement,"unexpectedSurvivors":unexpected,
              "retirementSignals":retirement_signals,"remaining":remaining,
              "sourcesUnchanged":before==after,"fixtureUnchanged":digest(binary)==provenance["fixtureSha256"]}
    (output/"verification.json").write_text(json.dumps(verified,indent=2))
    final=int(bool(rc or timed_out or unexpected or forced or remaining or before!=after or not verified["fixtureUnchanged"]))
    output.with_suffix(".exit").write_text(str(final)+"\n")
    print((output/"wrapper.log").read_text()[-14000:])
    print("NATIVE_TRANSITION_EXIT="+str(final))
    raise SystemExit(final)
sys.path.insert(0,str(Path(__file__).resolve().parent))
from run import handler,wait_report
from source_trace import SourceTrace
media=output/"fixture.mp4"
source=args.media.resolve() if args.media else output/"input.mp4"
if not source.is_file():
    subprocess.run(["ffmpeg","-v","error","-f","lavfi","-i","testsrc2=size=640x480:rate=24",
        "-f","lavfi","-i","sine=frequency=440:sample_rate=48000","-t","45","-c:v","libx264",
        "-preset","ultrafast","-pix_fmt","yuv420p","-g","48","-c:a","aac","-movflags","+faststart",str(source)],
        check=True,timeout=60)
subprocess.run(["ffmpeg","-hide_banner","-loglevel","error","-i",str(source),
    "-map","0:v:0","-map","0:a:0","-c","copy","-bsf:v",
    "h264_metadata=colour_primaries=1:transfer_characteristics=1:matrix_coefficients=1:video_full_range_flag=0",
    "-movflags","+faststart",str(media)],check=True,timeout=20)
completion=output/"completion.mp4"
subprocess.run(["ffmpeg","-v","error","-i",str(media),"-t","6","-map","0:v:0","-map","0:a:0",
    "-c","copy","-movflags","+faststart",str(completion)],check=True,timeout=20)
hls_dir=output/"source-hls";hls_dir.mkdir()
hls=hls_dir/"index.m3u8"
subprocess.run(["ffmpeg","-v","error","-i",str(media),"-map","0:v:0","-map","0:a:0","-c","copy",
    "-hls_time","2","-hls_playlist_type","vod","-hls_segment_filename",str(hls_dir/"segment-%03d.ts"),str(hls)],
    check=True,timeout=20)
trace=SourceTrace(media,completion,hls)
info=trace.info["main"]
if (info["width"],info["height"],info["fpsNumerator"],info["fpsDenominator"]) != (640,480,24,1) or info["duration"] < 40:
    raise RuntimeError("The transition requires a 640x480/24 fps H264/AAC source of at least 40 seconds")
trace.begin("native-transition","main",True)
# The suffix gate, rather than an artificial decoder slowdown, holds all three
# actual native contexts live. Opening bytes are ample for their first frames.
trace.get().rate*=10
server=ThreadingHTTPServer(("127.0.0.1",0),handler(media,trace,completion))
threading.Thread(target=server.serve_forever,daemon=True).start()
upstream="http://127.0.0.1:"+str(server.server_port)
report,control=output/"session.json",output/"command"
tests=json.loads(subprocess.check_output(["ctest","--test-dir",str(build),"--show-only=json-v1"],text=True))
launcher=list(next(t["command"] for t in tests["tests"] if t["name"]=="CompanionContracts"))
fixture_command=list(launcher);fixture_command[1]=str(build/"companion_browser_fixture")
fixture_command+=["--launcher-timeout-ms","210000",upstream,str(report),str(control),
                  "--gpu-store",str(store)]
driver_command=list(launcher);driver_command[1]=shutil.which("node")
driver_command+=["--launcher-timeout-ms","180000",str(Path(__file__).with_name("native-transition.cjs")),
                 str(report),str(control),str(output),upstream,str(chrome)]
wm_env=dict(os.environ)
if args.openbox_library_path: wm_env["LD_LIBRARY_PATH"]=str(args.openbox_library_path.resolve())
if args.openbox_data_path: wm_env["XDG_DATA_DIRS"]=str(args.openbox_data_path.resolve())
wm_log=(output/"openbox.log").open("w")
wm=subprocess.Popen([str(args.openbox),"--sm-disable"],env=wm_env,stdout=wm_log,stderr=subprocess.STDOUT)
fixture_log=(output/"fixture.log").open("w")
fixture=subprocess.Popen(fixture_command,cwd=ROOT,stdout=fixture_log,stderr=subprocess.STDOUT)
rc=1;fixture_rc=None
try:
    wait_report(report,fixture)
    with (output/"driver.log").open("w") as log:
        result=subprocess.run(driver_command,cwd=ROOT,stdout=log,stderr=subprocess.STDOUT)
    rc=result.returncode
    if rc and shutil.which("import"):
        subprocess.run(["import","-window","root",str(output/"failure-desktop.png")],timeout=10)
    print((output/"driver.log").read_text()[-12000:],flush=True)
finally:
    (output/"source-trace.json").write_text(json.dumps(trace.snapshot(),indent=2))
    trace.release();control.write_text("quit")
    fixture_rc=fixture.wait()
    fixture_log.close();server.shutdown();server.server_close()
    wm.terminate()
    try:wm.wait(timeout=5)
    except subprocess.TimeoutExpired:wm.kill();wm.wait()
    wm_log.close()
    print("FIXTURE_EXIT="+str(fixture_rc),flush=True)
raise SystemExit(rc or fixture_rc)
