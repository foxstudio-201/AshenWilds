"""Drive a creative flight across new terrain in the release renderer."""
import argparse
import csv
import math
import re
import shutil
import statistics
import subprocess
import tempfile
from pathlib import Path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path)
    parser.add_argument("--reuse-lod-cache", type=Path, metavar="PREVIOUS_RUN", help="reuse completed terrain sections from a previous replay with the same seed")
    parser.add_argument("--terrain", choices=("default", "flat", "sky"), default="default")
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--frames", type=int, default=600)
    parser.add_argument("--chunks", type=int, default=32)
    parser.add_argument("--warmup", type=int, default=150)
    parser.add_argument("--diagonal", action="store_true", help="cross both X and Z chunk boundaries during flight")
    parser.add_argument("--settled", action="store_true", help="wait for initial terrain streaming to finish before flying")
    parser.add_argument("--seed", type=int, default=95431)
    parser.add_argument("--world-time", type=int, default=110, help="starting day and weather clock in game seconds")
    parser.add_argument("--weather-time", type=float)
    parser.add_argument("--landscape", choices=("classic","highlands","regions","streams"), default="classic")
    parser.add_argument("--position", type=float, nargs=3, metavar=("X","Y","Z"))
    parser.add_argument("--yaw", type=float, default=0)
    parser.add_argument("--stationary", action="store_true", help="measure a fixed view without moving the player")
    parser.add_argument("--realtime", action="store_true", help="advance a stationary scene with the normal gameplay frame clock")
    parser.add_argument("--graphics-config", type=Path, help="copy graphics quality settings into the isolated replay profile")
    parser.add_argument("--window-size", type=int, nargs=2, default=(1280,720), metavar=("WIDTH","HEIGHT"))
    parser.add_argument("--pitch", type=float, default=-.23)
    parser.add_argument("--snapshot-start", action="store_true")
    parser.add_argument("--turn-test", action="store_true",
                        help="turn 180 degrees while stationary and measure visible chunk coverage by wall clock before flight")
    parser.add_argument("--turn-frames",type=int,default=600,help="frames to observe after the stationary turn")
    parser.add_argument("--reload-from", type=int, help="start at this radius, then switch to --chunks before flight")
    parser.add_argument("--clear-view", action="store_true", help="disable fog, mist and clouds for geometry inspection")
    parser.add_argument("--max-p95-ms", type=float, help="fail if the moving p95 frame time exceeds this threshold")
    parser.add_argument("--max-p99-ms", type=float, help="fail if the moving p99 frame time exceeds this threshold")
    args = parser.parse_args()
    if args.realtime and not args.stationary:
        parser.error("--realtime requires --stationary")
    if not -(1 << 63) <= args.seed < (1 << 63):
        parser.error("seed must fit a signed 64-bit integer")
    if not 2 <= args.chunks <= 4096:
        parser.error("view distance must be between 2 and 4096 chunks")
    if args.reload_from is not None and (not 2<=args.reload_from<=4096 or args.reload_from==args.chunks):
        parser.error("initial radius must be in 2..4096 and differ from the target")
    width,height_px=args.window_size
    if not (800<=width<=7680 and 540<=height_px<=4320) or args.stationary and args.diagonal:
        parser.error("unsupported window size or incompatible movement options")
    initial_chunks=args.reload_from or args.chunks
    if args.turn_test and args.turn_frames<12:
        parser.error("turn test needs at least 12 observation frames")
    turn_frames = args.turn_frames if args.turn_test else 0
    if args.frames < 240 or args.warmup < 150 or args.warmup + turn_frames + args.frames + 17 > 36000:
        parser.error("need at least 150 warmup and 240 moving frames, within the 36000-frame replay limit")
    args.output.mkdir(parents=True, exist_ok=True)
    run = Path(tempfile.mkdtemp(prefix=args.terrain + "-", dir=args.output.resolve()))
    worlds = run / "worlds"
    worlds.mkdir()
    if args.reuse_lod_cache:
        prior=args.reuse_lod_cache / "worlds" / ".terrain-lod"
        if not prior.is_dir():
            parser.error(f"no terrain section cache in {args.reuse_lod_cache}")
        shutil.copytree(prior,worlds / ".terrain-lod")
    save = worlds / "flight.realm"
    flat = {"default":0,"flat":1,"sky":4}[args.terrain]
    height = -42 if args.terrain=="flat" else 115
    origin_x,height,origin_z=args.position or (80.5,height,104.5)
    modern=args.landscape=="highlands"
    header=f'ASHEN_WORLD_6\n"Chunk flight" 1 {args.seed} 1 1 {flat} 1\n' if modern else f'ASHEN_WORLD_5\n"Chunk flight" 1 {args.seed} 1 1 {flat}\n'
    if args.landscape=="regions":
        header=f'ASHEN_WORLD_7\n"Chunk flight" 1 {args.seed} 1 1 {flat} 2\n'
    if args.landscape=="streams":
        header=f'ASHEN_WORLD_10\n"Chunk flight" 1 {args.seed} 1 1 {flat} 5\n'
    save.write_text(
        header+f'{origin_x} {height} {origin_z} {args.yaw} {args.pitch} 0 100 0\n0 0 0 0 '
        + '0 0 ' * 36 + f'{args.world_time} 0 1 15\n', encoding="ascii")
    if args.weather_time is not None:
        with save.open("a",encoding="ascii") as stream:
            stream.write(f"weatherTime {args.weather_time}\n")
    (run / "character.name").write_text("Traveler\n", encoding="ascii")
    (run / "appearance.cfg").write_text("wayfarer 1\n" + "0 0\n" * 9, encoding="ascii")
    config=args.graphics_config.read_text(encoding="utf-8-sig") if args.graphics_config else "AWG2"
    if config.splitlines()[0]!="AWG2":
        parser.error("expected an AWG2 graphics profile")
    (run / "graphics.cfg").write_text(config.rstrip()+f"\nviewDistanceChunks {initial_chunks}\nvsync 0\nframeCap 5\nwindowWidth {width}\nwindowHeight {height_px}\n", encoding="ascii")
    if args.clear_view:
        with (run/"graphics.cfg").open("a",encoding="ascii") as stream:
            stream.write("fog 0\nfloatingMist 0\nclouds 0\n")
    start = args.warmup + turn_frames
    stop = start + args.frames
    events = []

    def key(frame, code):
        events.extend([(frame, 2, code, 0), (frame + 1, 1, code, 0)])

    for frame, code in [(3, 257), (6, 264), (9, 257), (12, 257)]:
        key(frame, code)
    if args.reload_from:
        events.append((args.warmup-20,103,args.chunks,0))
    if args.turn_test:
        events.extend([(args.warmup - 1, 102, 0, 0), (args.warmup, 101, 0, 0)])
        for frame in range(args.warmup + 2, start, 6):
            events.append((frame, 102, 0, 0))
    if args.stationary:
        events.append((start,104,int(args.realtime),0))
    else:
        events.extend([(start, 2, 87, 0), (start + 2, 2, 341, 0),
                       (stop, 1, 87, 0), (stop, 1, 341, 0)])
    if args.snapshot_start:key(start+1,298)
    if args.diagonal:
        events.extend([(start, 2, 68, 0), (stop, 1, 68, 0)])
        events.sort(key=lambda e: e[0])
    key(stop + 2, 298)
    key(stop + 5, 256)
    events.extend([(stop + 8, 7, width//2, round(height_px*.62)), (stop + 8, 6, 0, 0), (stop + 9, 5, 0, 0)])
    key(stop + 11, 265)
    key(stop + 14, 265)
    events.append((stop + 17, 2, 257, 0))
    events.sort(key=lambda e:e[0])
    replay = run / "flight.rae"
    replay.write_text(f'c {len(events)}\n' + ''.join(
        f'e {f} {t} {a} {b} 0 0\n' for f, t, a, b in events), encoding="ascii")
    print(run, flush=True)
    with (run / "game.log").open("wb") as log:
        mode = "--settled-time-replay" if args.settled else "--time-replay"
        subprocess.run([args.executable.resolve(), mode, replay, run],
                       stdout=log, stderr=subprocess.STDOUT, check=True, timeout=1200)
    log = (run / "game.log").read_text(errors="replace")
    if args.realtime and "REPLAY: stationary camera using gameplay clock" not in log:
        raise RuntimeError("Game did not enable the normal gameplay clock")
    if f"REPLAY: view distance {initial_chunks} chunks" not in log:
        raise RuntimeError("Game did not use the requested view distance")
    if args.reload_from and log.count(f"TERRAIN RELOAD: {args.chunks} chunks")!=1:
        raise RuntimeError("Expected exactly one terrain reload at the new distance")
    cache = re.findall(r"HORIZON CACHE: (\d+) read, (\d+) written",log)
    if cache:
        print(f"LOD sections read from disk: {sum(int(r) for r,_ in cache)}, written: {sum(int(w) for _,w in cache)}")
    if "TERRAIN: uploaded " not in log:
        raise RuntimeError("Replay did not stream terrain")
    if args.turn_test:
        turn = re.search(r"TERRAIN TURN: ([\d.]+)", log)
        coverage = re.findall(r"TERRAIN COVERAGE: ([\d.]+) yaw ([-\d.]+) 8 (\d+)/(\d+) 16 (\d+)/(\d+) 32 (\d+)/(\d+)", log)
        if not turn or len(coverage)<2 or abs(math.remainder(float(coverage[1][1])-float(coverage[0][1]),2*math.pi))<3.0:
            raise RuntimeError("Stationary 180-degree camera turn was not observed")
        elapsed = [float(row[0])-float(turn[1]) for row in coverage[1:]]
        radii=[float(x) for x in re.findall(r"TERRAIN COVERAGE:[^\n]* reveal ([\d.]+)",log)]
        if len(radii)!=len(coverage) or any(radius!=args.chunks for radius in radii):
            raise RuntimeError("Terrain radius differed from the selected distance during the camera turn")
        for i,radius in enumerate((8,16,32)):
            if radius>args.chunks:
                continue
            counts = [(int(row[2+i*2]),int(row[3+i*2])) for row in coverage[1:]]
            if any(total==0 for _,total in counts):
                raise RuntimeError("Empty camera sector")
            first = next((t for t,(ready,total) in zip(elapsed,counts) if ready==total),None)
            near_two = min(range(len(elapsed)),key=lambda j:abs(elapsed[j]-2))
            ready,total=counts[near_two]
            complete = f"{first:.2f}s" if first is not None else f"not reached in {elapsed[-1]:.2f}s"
            print(f"Turn, radius {radius}: {ready}/{total} columns at {elapsed[near_two]:.2f}s; full coverage {complete}")
    if args.settled and "initial streaming queue drained before flight" not in log:
        raise RuntimeError("Flight did not wait for the full initial terrain")
    saved = save.read_text().splitlines()
    if saved[:2]!=header.splitlines() or f"window {width}x{height_px}" not in log:
        raise RuntimeError("Wrong saved terrain version or window size")
    position = saved[2].split()
    dx, dz = float(position[0]) - origin_x, float(position[2]) - origin_z
    travel = math.hypot(dx, dz)
    if (travel>.05 if args.stationary else travel<32) or (args.diagonal and min(abs(dx), abs(dz)) < 16):
        raise RuntimeError(f"Flight covered only {travel:.1f} blocks; inspect replay in {run}")
    with (run / "frame-times.csv").open() as stream:
        samples = [float(r["frame_ms"]) if "frame_ms" in r else float(r["update_ms"]) + float(r["render_present_ms"])
                   for r in csv.DictReader(stream) if start <= int(r["frame"]) < stop]
    if len(samples) != args.frames:
        raise RuntimeError("Incomplete frame series")
    ordered = sorted(samples)
    fastest_window = min(sum(samples[i:i+60]) for i in range(len(samples)-59))
    p95 = ordered[math.ceil(.95*len(samples))-1]
    p99 = ordered[math.ceil(.99*len(samples))-1]
    print(f"{travel:.1f} blocks, {len(samples)} frames, {1000/statistics.mean(samples):.1f} FPS, "
          f"mean {statistics.mean(samples):.2f} ms, median {statistics.median(samples):.2f} ms, p95 {p95:.2f} ms, p99 {p99:.2f} ms, max {max(samples):.2f} ms, "
          f"{sum(x>33.33 for x in samples)} frames >33.33 ms")
    if fastest_window > 0:
        print(f"Fastest 60 consecutive frames: {60000/fastest_window:.1f} FPS")
    print(next(line for line in reversed(log.splitlines()) if "TERRAIN: uploaded " in line))
    if ((args.max_p95_ms is not None and p95 > args.max_p95_ms) or
            (args.max_p99_ms is not None and p99 > args.max_p99_ms)):
        raise SystemExit("Frame-time budget exceeded")


if __name__ == "__main__":
    main()
