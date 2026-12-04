"""Summarize one session's render CSV segments using only the standard library."""
import argparse
import csv
from datetime import datetime, timezone
import glob
import math
from pathlib import Path
import re
import statistics


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("inputs", nargs="*", help="CSV paths or quoted wildcard for one session")
    parser.add_argument("--latest", type=Path, help="Select the latest CSV session in this Logs directory")
    parser.add_argument("--output", required=True, type=Path, help="Markdown report path")
    parser.add_argument("--skip-frames", type=int, default=120, help="Ignore startup frame IDs (default: 120)")
    parser.add_argument("--include-background", action="store_true", help="Include unfocused and resume frames (schema 5)")
    parser.add_argument("--target-fps", type=float, default=60, help="Frame budget target (default: 60)")
    parser.add_argument("--minimum-schema", type=int, default=8, help="Instrumentation version expected for current code")
    args = parser.parse_args()
    if not math.isfinite(args.target_fps) or not 1 <= args.target_fps <= 1000:
        parser.error("--target-fps must be between 1 and 1000")
    if args.minimum_schema < 1 or args.skip_frames < 0:
        parser.error("--minimum-schema must be positive and --skip-frames cannot be negative")
    if args.latest:
        if args.inputs:
            parser.error("Use either --latest or explicit CSV inputs")
        candidates = list(args.latest.glob("*-frames-*.csv"))
        if not candidates:
            parser.error(f"No frame CSV files in {args.latest}")
        newest = max(candidates, key=lambda path: path.stat().st_mtime_ns)
        prefix = newest.name.rsplit("-frames-", 1)[0]
        args.inputs = [str(args.latest / (prefix + "-frames-*.csv"))]
    paths = sorted({Path(p).resolve() for pattern in args.inputs for p in glob.glob(pattern)})
    if not paths:
        parser.error("No CSV files matched")
    sessions = {str(p).rsplit("-frames-", 1)[0] for p in paths}
    if len(sessions) != 1:
        parser.error("Select exactly one session; summarize other sessions separately")

    records = {}
    skipped_rows = 0
    background_rows = 0
    metrics = ["frame_interval_ms", "cpu_draw_ms", "swap_ms", "sync_ms", "prepare_ms",
               "world_ms", "post_ms", "ui_ms", "draw_calls", "world_calls", "ui_calls",
               "post_calls", "legacy_estimated_calls", "text_barriers", "instances",
               "upload_bytes", "buffer_growths", "max_batch", "actors", "bitmap_chars"]
    required = ["frame", "width", "height", "hdr", "bloom", "edge_blur"] + metrics
    model_metrics = ["model_calls", "model_instances", "model_triangles", "model_mesh_uploads",
                     "model_pose_evaluations", "model_pose_cache_hits", "model_upload_bytes"]
    loop_metrics = ["event_ms", "update_ms", "wait_ms"]
    loop_settings = ["target_fps", "vsync", "focused", "resumed"]
    cache_metrics = ["model_persistent_pose_hits", "model_palette_builds", "model_pose_cache_bytes"]
    update_metrics = ["cpu_frame_ms", "gameplay_ms", "society_ms", "monitor_ms",
                      "scene_creates", "scene_removes", "visible_actors"]
    submit_metrics = ["model_submit_ms", "primitive_submit_ms", "font_raster_ms",
                      "font_upload_ms", "font_upload_calls"]
    optional_metrics = model_metrics + loop_metrics + cache_metrics + update_metrics + submit_metrics
    for path in paths:
        with path.open(encoding="utf-8-sig", newline="") as stream:
            reader = csv.DictReader(stream)
            if not set(required).issubset(reader.fieldnames or []):
                parser.error(f"Unsupported CSV schema: {path}")
            for row in reader:
                try:
                    if None in row or any(value is None for value in row.values()):
                        raise ValueError("incomplete or extra CSV fields")
                    numeric = {key: float(row[key]) for key in required + optional_metrics + loop_settings + ["elapsed_ms"] if key in row}
                    if not all(math.isfinite(value) and value >= 0 for value in numeric.values()):
                        raise ValueError("invalid numeric field")
                    frame = int(numeric["frame"])
                    if numeric["frame_interval_ms"] <= 0 or frame != numeric["frame"]:
                        raise ValueError("invalid frame interval or frame ID")
                    if not args.include_background and (numeric.get("focused", 1) == 0 or numeric.get("resumed", 0) != 0):
                        background_rows += 1
                        continue
                    if frame > args.skip_frames:
                        records[frame] = numeric
                except (ValueError, TypeError):
                    skipped_rows += 1
    if not records:
        parser.error("No usable frames; reduce --skip-frames for a short run")
    rows = [records[key] for key in sorted(records)]
    metrics += [key for key in optional_metrics if all(key in row for row in rows)]
    session = next(iter(sessions))
    event_path = Path(session + "-events.log")
    event_text = event_path.read_text(encoding="utf-8-sig", errors="replace") if event_path.is_file() else ""
    schema_match = re.search(r"\bschema=(\d+)\b", event_text)
    schema = int(schema_match.group(1)) if schema_match else 0
    latest_write = datetime.fromtimestamp(max(path.stat().st_mtime for path in paths), timezone.utc)
    settings = sorted({tuple(int(row[k]) for k in ("width", "height", "hdr", "bloom", "edge_blur")) for row in rows})
    pacing = sorted({(row.get("target_fps"), row.get("vsync")) for row in rows}, key=repr)
    lines = ["# Renderer profile (measured CSV)", "",
             f"Session: `{session}`", "",
             f"Latest CSV write (UTC): {latest_write.isoformat()}; logged schema: {schema or 'unknown'}.",
             f"Expected instrumentation schema: {args.minimum_schema}. " +
             ("Current instrumentation is present; compare the same scene/settings."
              if schema >= args.minimum_schema else
              "WARNING: this older run cannot verify the current optimization."), "",
             f"Frames: {len(rows)}; IDs {min(records)}..{max(records)}; malformed rows skipped: {skipped_rows}.",
             f"Startup frame IDs <= {args.skip_frames} excluded. Rotated-away frames are unavailable.", "",
             f"Settings (width, height, HDR, Bloom, edge blur): {settings}", "",
             f"Pacing (software FPS cap, requested VSync; None means older schema): {pacing}",
             f"Background/resume rows excluded: {background_rows}. --include-background keeps them.", "",
             "Times are CPU wall-clock measurements, not GPU timer queries.",
             "Submit timings can include driver waits; font_upload_ms is nested in primitive_submit_ms.",
             "Mixed settings should be measured again in separate runs for comparison.", "",
             "로그 스키마 3부터 instances는 글자 도형을, upload_bytes는 신규 글자 캐시 전송량을 포함합니다.",
             "bitmap_chars는 스키마 3에서 출력 문자 수이며 공백을 포함합니다. 스키마는 events.log에서 확인하세요.", "",
             "스키마 4: model_instances는 파트 수, upload_bytes는 모델 전송도 포함합니다. 모델 지표는 별도 열입니다.",
             "legacy_estimated_calls에는 모델 파트별 단독 그리기 추정이 추가되어 스키마 3과 직접 비교할 수 없습니다.", "",
             "스키마 5: GLFW 이벤트/갱신/대기 시간을 별도 기록합니다. wait_ms는 의도한 대기와 그 중 처리한 이벤트를 포함합니다.",
             "VSync의 swap_ms와 소프트웨어 제한의 wait_ms는 렌더링 연산 시간과 구분해야 합니다.", "",
             "스키마 6: 프레임 간 포즈 캐시와 cpu_frame_ms를 기록합니다.",
             "스키마 7: gameplay_ms/society_ms/monitor_ms와 Actor 생성·삭제/가시 수를 구분합니다.",
             "스키마 8: 모델/도형 제출과 글자 생성/업로드 CPU 시간을 구분하며 GPU 실행 시간은 측정하지 않습니다.",
             "actors는 지면 청크를 묶은 뒤 감소할 수 있으며 화면 물체/타일 수와 같은 뜻이 아닙니다.",
             "백분위는 기존 도구의 nearest-rank(ceil(N*p)-1) 방식입니다.", "",
             "| Metric | Mean | p50 | p95 | p99 | Max |", "|---|---:|---:|---:|---:|---:|"]
    for key in metrics:
        values = sorted(row[key] for row in rows)
        percentile = lambda p: values[max(0, math.ceil(len(values) * p) - 1)]
        lines.append(f"| {key} | {statistics.fmean(values):.3f} | {percentile(.50):.3f} | {percentile(.95):.3f} | {percentile(.99):.3f} | {values[-1]:.3f} |")
    total_interval = sum(row["frame_interval_ms"] for row in rows)
    actual = sum(row["draw_calls"] for row in rows)
    estimated = sum(row["legacy_estimated_calls"] for row in rows)
    budget = 1000 / args.target_fps
    over_budget = sum(row["frame_interval_ms"] > budget for row in rows)
    over_tolerance = sum(row["frame_interval_ms"] > budget * 1.08 for row in rows)
    severe = sum(row["frame_interval_ms"] > budget * 2 for row in rows)
    lines += ["", f"Observed cadence: {1000 * len(rows) / total_interval if total_interval else 0:.2f} FPS.",
              f"Target: {args.target_fps:g} FPS; nominal budget {budget:.6f} ms.",
              f"Over nominal budget: {over_budget}/{len(rows)} ({100 * over_budget / len(rows):.2f}%).",
              f"Over 8% timing tolerance ({budget * 1.08:.3f} ms): {over_tolerance}/{len(rows)} "
              f"({100 * over_tolerance / len(rows):.2f}%). Over two budgets: {severe}.",
              "Averages and a timing tolerance do not prove a fixed frame rate; inspect p95/p99 and spikes.",
              f"Call reduction vs same-frame legacy rule estimate: {100 * (1 - actual / estimated) if estimated else 0:.2f}%.",
              "The legacy estimate is not a benchmark of the previous renderer, nor an FPS speedup.", "",
              "## Slowest frame intervals", ""]
    spike_columns = ["frame", "elapsed_ms", "frame_interval_ms", "update_ms", "gameplay_ms",
                     "society_ms", "monitor_ms", "cpu_draw_ms", "sync_ms", "prepare_ms",
                     "world_ms", "ui_ms", "swap_ms", "draw_calls", "actors", "visible_actors",
                     "scene_creates", "scene_removes", "model_submit_ms", "primitive_submit_ms",
                     "font_raster_ms", "font_upload_ms", "font_upload_calls"]
    spike_columns = [key for key in spike_columns if all(key in row for row in rows)]
    lines += ["| " + " | ".join(spike_columns) + " |",
              "| " + " | ".join("---:" for _ in spike_columns) + " |"]
    for row in sorted(rows, key=lambda r: r["frame_interval_ms"], reverse=True)[:12]:
        lines.append("| " + " | ".join(f"{row[key]:.3f}" for key in spike_columns) + " |")
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(args.output.resolve())


if __name__ == "__main__":
    main()
