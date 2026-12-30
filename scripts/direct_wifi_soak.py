#!/usr/bin/env python3

import argparse
import json
import serial
import time
from datetime import datetime, timezone
from pathlib import Path


def utc_now():
    return datetime.now(timezone.utc).isoformat(timespec="seconds")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--port", default="/dev/ttyACM1")
    parser.add_argument("--duration-seconds", type=int, default=28800)
    parser.add_argument("--reply-pairs", type=int, default=100)
    parser.add_argument(
        "--output",
        default="docs/evidence/issue-20-direct-wifi-soak.json",
    )
    args = parser.parse_args()

    output = Path(args.output)
    output.parent.mkdir(parents=True, exist_ok=True)
    serial_log = output.with_suffix(".serial.log")
    run_started = utc_now()
    serial_log.write_text("", encoding="utf-8")
    output.write_text(
        json.dumps(
            {
                "run_started_utc": run_started,
                "completed": False,
                "phase": "reply_pairs",
                "duration_seconds": args.duration_seconds,
                "command_reply_pairs_sent": 0,
                "valid_reply_pairs": 0,
            },
            indent=2,
        )
        + "\n",
        encoding="utf-8",
    )

    sent_pairs = 0
    valid_replies = 0
    live_states = 0
    stale_states = 0
    live_to_stale = 0
    stale_to_live = 0
    communication_status = "unknown"

    def log_line(line):
        with serial_log.open("a", encoding="utf-8") as log:
            log.write(f"{utc_now()} {line}\n")

    def save_progress(start_iso, started, completed):
        elapsed = int(time.monotonic() - started)
        result = {
            "start_utc": start_iso,
            "last_updated_utc": utc_now(),
            "duration_seconds": args.duration_seconds,
            "elapsed_seconds": elapsed,
            "completed": completed,
            "port": args.port,
            "command_reply_pairs_sent": sent_pairs,
            "valid_reply_pairs": valid_replies,
            "valid_reply_percent": (
                valid_replies * 100.0 / sent_pairs if sent_pairs else 0.0
            ),
            "live_status_lines": live_states,
            "stale_status_lines": stale_states,
            "live_to_stale_transitions": live_to_stale,
            "stale_to_live_transitions": stale_to_live,
        }
        output.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")

    with serial.Serial(args.port, 115200, timeout=0.2) as giga:
        giga.reset_input_buffer()
        time.sleep(5)

        for index in range(args.reply_pairs):
            while giga.in_waiting:
                line = giga.readline().decode("ascii", "replace").strip()
                if line:
                    log_line(line)
            time.sleep(0.1)
            frame = (
                '{"v":2,"type":"confirm_time","year":2025,'
                '"month":12,"day":28,"weekday":1,"minute":550}\n'
            )
            giga.write(frame.encode("ascii"))
            sent_pairs += 1

            deadline = time.monotonic() + 3.0
            valid_reply = False
            while time.monotonic() < deadline:
                line = giga.readline().decode("ascii", "replace").strip()
                if not line:
                    continue
                log_line(line)
                if "Clock correction: Rejected" in line:
                    valid_replies += 1
                    valid_reply = True
                    break
                if "Communication: Live" in line:
                    communication_status = "live"
                    live_states += 1
                elif "Communication: Stale" in line:
                    communication_status = "stale"
                    stale_states += 1
            log_line(
                f"Pair {index + 1}: "
                f"{'VALID' if valid_reply else 'NO_ACK'}"
            )
            time.sleep(0.05)

        start_iso = utc_now()
        started = time.monotonic()
        save_progress(start_iso, started, False)
        last_progress = started
        while time.monotonic() - started < args.duration_seconds:
            time.sleep(0.25)
            while giga.in_waiting:
                line = giga.readline().decode("ascii", "replace").strip()
                if not line:
                    continue
                log_line(line)

                previous_status = communication_status
                if "Communication: Live" in line:
                    communication_status = "live"
                    live_states += 1
                elif "Communication: Stale" in line:
                    communication_status = "stale"
                    stale_states += 1

                if previous_status == "live" and communication_status == "stale":
                    live_to_stale += 1
                elif previous_status == "stale" and communication_status == "live":
                    stale_to_live += 1

            if time.monotonic() - last_progress >= 60:
                save_progress(start_iso, started, False)
                last_progress = time.monotonic()

        save_progress(start_iso, started, True)
        print(output.read_text(encoding="utf-8"), end="")


if __name__ == "__main__":
    main()
