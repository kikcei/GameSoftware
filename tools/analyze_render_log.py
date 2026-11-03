"""Summarize one session's render CSV segments using only the standard library."""
import argparse
import csv
import glob
import math
from pathlib import Path
import statistics


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("inputs", nargs="+", help="CSV paths or quoted wildcard for one session")
    parser.add_argument("--output", required=True, type=Path, help="Markdown report path")
    parser.add_argument("--skip-frames", type=int, default=120, help="Ignore startup frame IDs (default: 120)")
    parser.add_argument("--include-background", action="store_true", help="Include unfocused and resume frames (schema 5)")
    args = parser.parse_args()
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
    for path in paths:
        with path.open(encoding="utf-8-sig", newline="") as stream:
            reader = csv.DictReader(stream)
            if not set(required).issubset(reader.fieldnames or []):
                parser.error(f"Unsupported CSV schema: {path}")
            for row in reader:
                try:
                    numeric = {key: float(row[key]) for key in required + model_metrics + loop_metrics + loop_settings if key in row}
                    if not all(math.isfinite(value) and value >= 0 for value in numeric.values()):
                        raise ValueError("invalid numeric field")
                    frame = int(numeric["frame"])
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
    metrics += [key for key in model_metrics + loop_metrics if all(key in row for row in rows)]
    settings = sorted({tuple(int(row[k]) for k in ("width", "height", "hdr", "bloom", "edge_blur")) for row in rows})
    pacing = sorted({(row.get("target_fps"), row.get("vsync")) for row in rows}, key=repr)
    lines = ["# Renderer profile (measured CSV)", "",
             f"Session: `{next(iter(sessions))}`", "",
             f"Frames: {len(rows)}; IDs {min(records)}..{max(records)}; malformed rows skipped: {skipped_rows}.",
             f"Startup frame IDs <= {args.skip_frames} excluded. Rotated-away frames are unavailable.", "",
             f"Settings (width, height, HDR, Bloom, edge blur): {settings}", "",
             f"Pacing (software FPS cap, requested VSync; None means older schema): {pacing}",
             f"Background/resume rows excluded: {background_rows}. --include-background keeps them.", "",
             "Times are CPU wall-clock measurements, not GPU timer queries.",
             "Mixed settings should be measured again in separate runs for comparison.", "",
             "로그 스키마 3부터 instances는 글자 도형을, upload_bytes는 신규 글자 캐시 전송량을 포함합니다.",
             "bitmap_chars는 스키마 3에서 출력 문자 수이며 공백을 포함합니다. 스키마는 events.log에서 확인하세요.", "",
             "스키마 4: model_instances는 파트 수, upload_bytes는 모델 전송도 포함합니다. 모델 지표는 별도 열입니다.",
             "legacy_estimated_calls에는 모델 파트별 단독 그리기 추정이 추가되어 스키마 3과 직접 비교할 수 없습니다.", "",
             "스키마 5: GLFW 이벤트/갱신/대기 시간을 별도 기록합니다. wait_ms는 의도한 대기와 그 중 처리한 이벤트를 포함합니다.",
             "VSync의 swap_ms와 소프트웨어 제한의 wait_ms는 렌더링 연산 시간과 구분해야 합니다.", "",
             "| Metric | Mean | p50 | p95 | p99 | Max |", "|---|---:|---:|---:|---:|---:|"]
    for key in metrics:
        values = sorted(row[key] for row in rows)
        percentile = lambda p: values[max(0, math.ceil(len(values) * p) - 1)]
        lines.append(f"| {key} | {statistics.fmean(values):.3f} | {percentile(.50):.3f} | {percentile(.95):.3f} | {percentile(.99):.3f} | {values[-1]:.3f} |")
    total_interval = sum(row["frame_interval_ms"] for row in rows)
    actual = sum(row["draw_calls"] for row in rows)
    estimated = sum(row["legacy_estimated_calls"] for row in rows)
    lines += ["", f"Observed cadence: {1000 * len(rows) / total_interval if total_interval else 0:.2f} FPS.",
              f"Call reduction vs same-frame legacy rule estimate: {100 * (1 - actual / estimated) if estimated else 0:.2f}%.",
              "The legacy estimate is not a benchmark of the previous renderer, nor an FPS speedup.", "",
              "## Slowest frame intervals", "",
              "| Frame | Interval ms | Draw ms | Swap ms | Calls |", "|---|---:|---:|---:|---:|"]
    for row in sorted(rows, key=lambda r: r["frame_interval_ms"], reverse=True)[:10]:
        lines.append(f'| {int(row["frame"])} | {row["frame_interval_ms"]:.3f} | {row["cpu_draw_ms"]:.3f} | {row["swap_ms"]:.3f} | {int(row["draw_calls"])} |')
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(args.output.resolve())


if __name__ == "__main__":
    main()
