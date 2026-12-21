"""Exercise the local alarm flow on a dedicated target, leaving real history and stopping the simulator."""
import argparse
import json
import os
import time
from urllib.error import HTTPError
from urllib.parse import urlencode
from urllib.request import Request, urlopen


def check(condition, message):
    if not condition:
        raise RuntimeError(message)


def api(path, role="ADMIN", body=None, expected=200):
    headers = {"Authorization": "Bearer " + os.environ["RUOYI_" + role + "_TOKEN"]}
    payload = None
    if body is not None:
        headers["Content-Type"] = "application/json"
        payload = json.dumps(body).encode()
    request = Request("http://127.0.0.1:8080" + path, payload, headers)
    try:
        response = urlopen(request, timeout=6)
    except HTTPError as error:
        response = error
    with response:
        result = json.load(response)
    check(result["code"] == expected, f"{path}: expected {expected}, got {result['code']}")
    return result


def board():
    return api("/media/monitor")["data"]


def command(target, temp, running=True, expected=200):
    api("/media/monitor/simulator", body={"terminalId": target, "temperature": temp,
        "running": running}, expected=expected)


def sample(target, temp, active):
    previous = board()["sensor"]["lastSample"]
    command(target, temp)
    deadline = time.monotonic() + 6
    while time.monotonic() < deadline:
        time.sleep(0.2)
        sensor = board()["sensor"]
        if (sensor["fresh"] and sensor["lastSample"] > previous
                and sensor["readings"][-1]["value"] == temp):
            check(sensor["active"] == active, f"unexpected alarm state at {temp}")
            return
    raise RuntimeError(f"missing MQTT sample for {temp}")


def feed(terminal, live=True):
    query = urlencode({"terminalId": terminal, "includeLive": str(live).lower()})
    rows = api("/api/display/publications?" + query, "DISPLAY")["data"]
    return {row["id"]: row for row in rows}


def smoke(target, other):
    info = board()
    check(info["connected"] and not info["sensor"]["running"], "MQTT must be ready and simulator idle")
    known = {t["id"] for t in info["terminals"]}
    check(target != other and {target, other} <= known, "choose two different registered terminals")
    api("/media/monitor", "DISPLAY", expected=403)
    api("/media/monitor/preview?event=1", "DISPLAY", expected=403)
    api("/media/monitor/simulator", "DISPLAY",
        {"running": False, "terminalId": target, "temperature": 26}, expected=403)
    before = feed(target)
    check(all(row.get("alarm") is False for row in before.values()), "unexpected alarm before test")
    previous = [row["id"] for row in info["history"]]
    try:
        command("", 55, expected=400)
        sample(target, 49.9, False)
        sample(target, 50, True)
        command(other, 55, expected=409)
        current = feed(target)
        added = current.keys() - before.keys()
        check(len(added) == 1, "expected one new publication")
        key = next(iter(added))
        check(current[key]["type"] == "live" and current[key]["liveTicket"], "missing live ticket")
        check(current[key].get("alarm") is True, "missing explicit alarm marker")
        check(all(current[i].get("alarm") is False for i in before), "manual publication marked as alarm")
        check(key not in feed(other) and key not in feed(target, False), "visibility failure")
        sample(target, 68, True)
        sample(target, 45, True)
        check(feed(target)[key]["version"] == current[key]["version"], "alarm was republished")
        sample(target, 44.9, False)
        restored = feed(target)
        check(restored.keys() == before.keys(), "unexpected publications after recovery")
        check(all(restored[i]["version"] == row["version"] for i, row in before.items()),
              "manual publication changed during the alarm")
        records = board()["history"]
        check(records[0]["reason"] == "normal" and records[0]["terminalId"] == target
              and [r["id"] for r in records[1:]] == previous[:29], "history mismatch")
    finally:
        command(target, 26, running=False)
    print("PASS: MQTT thresholds, targeted live, permissions, one event, recovery")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("target", help="registered test terminalId which will receive a live alarm")
    parser.add_argument("other", help="different terminalId to check isolation")
    args = parser.parse_args()
    smoke(args.target, args.other)
