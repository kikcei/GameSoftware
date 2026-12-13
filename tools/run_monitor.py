"""Loopback-only monitoring server; no third-party packages required."""
from __future__ import annotations

import argparse
import copy
import json
import math
import os
from pathlib import Path
import threading
import time
import uuid
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import urlsplit

ROOT = Path(__file__).resolve().parents[1]
ASSETS = ROOT / "Monitoring"
MAX_MESSAGE_BYTES = 2 * 1024 * 1024
MAX_SNAPSHOT_BYTES = 128 * 1024 * 1024


def now_ms():
    return int(time.time() * 1000)


def text(value, label, limit=500, required=True):
    if not isinstance(value, str) or len(value) > limit or (required and not value.strip()):
        raise ValueError(f"Invalid {label}")
    return value


def valid_snapshot(data):
    if not isinstance(data, dict) or data.get("schemaVersion") != 1:
        raise ValueError("Expected snapshot schemaVersion=1")
    text(data.get("sessionId"), "sessionId", 128)
    for key in ("timestampMs", "sequence"):
        value = data.get(key)
        if isinstance(value, bool) or not isinstance(value, int) or value < 0:
            raise ValueError(f"Invalid {key}")
    for key in ("npcs", "mobs", "villages", "events"):
        if not isinstance(data.get(key), list) or not all(isinstance(row, dict) for row in data[key]):
            raise ValueError(f"Expected {key} array of objects")
    for key in ("player", "counts", "combat"):
        if not isinstance(data.get(key), dict):
            raise ValueError(f"Expected {key} object")
    def number(value, name):
        if isinstance(value, bool) or not isinstance(value, (int, float)) or abs(value) > 1e16 or not math.isfinite(value):
            raise ValueError(f"Invalid numeric {name}")
    for key in ("x", "y", "health", "level"):
        number(data["player"].get(key), f"player.{key}")
    for key in ("npcs", "mobs", "villages", "loadedChunks"):
        value = data["counts"].get(key)
        if isinstance(value, bool) or not isinstance(value, int) or value < 0:
            raise ValueError(f"Invalid counts.{key}")
    if data["counts"]["npcs"] != len(data["npcs"]) or data["counts"]["mobs"] != len(data["mobs"]):
        raise ValueError("Entity counts must match arrays")
    for kind in ("npcs", "villages"):
        seen = set()
        for row in data[kind]:
            identifier = text(row.get("id"), f"{kind}.id", 128)
            if identifier in seen:
                raise ValueError(f"Duplicate {kind} id")
            seen.add(identifier)
    for row in data["npcs"]:
        for key in ("villageId", "mood", "trait", "state"):
            text(row.get(key), f"npc.{key}", 128, required=False)
        for key in ("x", "y", "chunkX", "chunkY", "inheritedSeconds", "distance", "gathered", "waypoint"):
            number(row.get(key), f"npc.{key}")
    for row in data["villages"]:
        for key in ("name", "kind", "classification", "atmosphere"):
            text(row.get(key), f"village.{key}", 200)
        for key in ("chunkX", "chunkY", "npcCount", "mobCount", "houses"):
            number(row.get(key), f"village.{key}")
    for row in data["mobs"]:
        for key in ("id", "x", "y", "health", "maxHealth"):
            number(row.get(key), f"mob.{key}")
        text(row.get("state"), "mob.state", 64)
    for row in data["events"]:
        StateStore.validate_event(row)
        text(row.get("id"), "event.id", 128)
    for key in ("homes", "villageNews", "letters"):
        if key not in data:
            continue
        limit = 100500 if key == "homes" else 10000
        if not isinstance(data[key], list) or len(data[key]) > limit or not all(isinstance(row, dict) for row in data[key]):
            raise ValueError(f"Invalid {key} array")
    for row in data.get("homes", []):
        for key in ("id", "villageId", "ownerId", "reservedBy"):
            text(row.get(key), f"home.{key}", 128, required=key in ("id", "villageId"))
        for key in ("x", "y"):
            number(row.get(key), f"home.{key}")
    for row in data.get("villageNews", []):
        for key in ("knownByVillageId", "originVillageId", "headline", "status"):
            text(row.get(key), f"news.{key}", 200)
        number(row.get("version"), "news.version")
    for row in data.get("letters", []):
        for key in ("courierId", "fromVillageId", "toVillageId"):
            text(row.get(key), f"letter.{key}", 128)
        for key in ("x", "y"):
            number(row.get(key), f"letter.{key}")
        versions = row.get("reportVersions")
        if not isinstance(versions, list) or len(versions) != 7 or not all(type(v) is int and 0 <= v <= 4294967295 for v in versions):
            raise ValueError("Invalid letter.reportVersions")
        if not isinstance(row.get("returning"), bool):
            raise ValueError("Invalid letter.returning")
    if "communication" in data:
        if not isinstance(data["communication"], dict):
            raise ValueError("Invalid communication")
        for key in ("lettersSent", "lettersDelivered", "conversations", "migrations"):
            value = data["communication"].get(key)
            if type(value) is not int or value < 0:
                raise ValueError(f"Invalid communication.{key}")
    # New observations are optional, so schema-1 snapshots from older builds remain valid.
    def integer(value, name, low=0, high=1000000000000):
        if type(value) is not int or not low <= value <= high:
            raise ValueError(f"Invalid integer {name}")

    def flag(row, key):
        if not isinstance(row.get(key), bool):
            raise ValueError(f"Invalid boolean {key}")

    def rows(key, limit):
        value = data.get(key, [])
        if not isinstance(value, list) or len(value) > limit or not all(isinstance(row, dict) for row in value):
            raise ValueError(f"Invalid {key} array")
        return value

    for mob in data["mobs"]:
        if "source" in mob and mob["source"] not in ("region", "convoy"):
            raise ValueError("Invalid mob.source")
        if "worldBoss" in mob:
            integer(mob["worldBoss"], "mob.worldBoss", 0, 2)
    for bond in rows("npcBonds", 512):
        text(bond.get("firstId"), "bond.firstId", 128)
        text(bond.get("secondId"), "bond.secondId", 128)
        integer(bond.get("affinity"), "bond.affinity", -20, 20)
        integer(bond.get("meetings"), "bond.meetings", 0, 1000000)
        flag(bond, "reconciled")
    for shipment in rows("shipments", 256):
        for key in ("courierId", "fromVillageId", "toVillageId", "item"):
            text(shipment.get(key), f"shipment.{key}", 128)
        integer(shipment.get("quantity"), "shipment.quantity")
        integer(shipment.get("separated", 0), "shipment.separated", 0, min(2, shipment["quantity"]))
        flag(shipment, "returning")
    if "resourceRegrowth" in data:
        resource = data["resourceRegrowth"]
        if not isinstance(resource, dict):
            raise ValueError("Invalid resourceRegrowth")
        number(resource.get("elapsed"), "resourceRegrowth.elapsed")
        integer(resource.get("activeCooldowns"), "resourceRegrowth.activeCooldowns", 0, 8192)
    if "world" in data:
        world = data["world"]
        if not isinstance(world, dict):
            raise ValueError("Invalid world")
        for key in ("stageTwo", "saveWritable"):
            flag(world, key)
        text(world.get("saveStatus"), "world.saveStatus", 500, required=False)
        for key in ("elapsedSeconds", "toughness", "strength"):
            number(world.get(key), f"world.{key}")
            if world[key] < 0:
                raise ValueError(f"Negative world.{key}")
        integer(world.get("generation"), "world.generation", 1)
        deaths = world.get("deaths")
        if not isinstance(deaths, list) or len(deaths) != 3:
            raise ValueError("Invalid world.deaths")
        for count in deaths:
            integer(count, "world.deaths", 0, 1000000000)
        raids, patrols = world.get("raids"), world.get("patrols")
        if not isinstance(raids, list) or len(raids) != 2 or not all(isinstance(row, dict) for row in raids):
            raise ValueError("Invalid world.raids")
        for raid, kind in zip(raids, ("champion", "calamity")):
            if raid.get("kind") != kind:
                raise ValueError("Invalid raid.kind")
            flag(raid, "active")
            for key in ("regionX", "regionY"):
                integer(raid.get(key), f"raid.{key}", -1000000000000)
            integer(raid.get("cycle"), "raid.cycle")
            for key in ("nextInSeconds", "remainingSeconds", "healthFraction"):
                number(raid.get(key), f"raid.{key}")
                if raid[key] < 0:
                    raise ValueError(f"Negative raid.{key}")
            if raid["healthFraction"] > 1:
                raise ValueError("Invalid raid.healthFraction")
        if not isinstance(patrols, list) or len(patrols) != 7 or not all(isinstance(row, dict) for row in patrols):
            raise ValueError("Invalid world.patrols")
        for village, patrol in enumerate(patrols):
            if type(patrol.get("village")) is not int or patrol["village"] != village:
                raise ValueError("Invalid patrol.village")
            for key in ("active", "escorting", "returning", "recovering"):
                flag(patrol, key)
            for key in ("level", "kills", "weapon"):
                integer(patrol.get(key), f"patrol.{key}")
            for key in ("x", "y", "health", "maxHealth"):
                number(patrol.get(key), f"patrol.{key}")
            if not 0 <= patrol["health"] <= patrol["maxHealth"]:
                raise ValueError("Invalid patrol health")
        logistics = world.get("logistics")
        if not isinstance(logistics, dict):
            raise ValueError("Invalid world.logistics")
        integer(logistics.get("escortVillage"), "logistics.escortVillage", -1, 6)
        integer(logistics.get("escortDuty"), "logistics.escortDuty", 0, 4)
        for key in ("ambushSlot", "recoverySlot"):
            integer(logistics.get(key), f"logistics.{key}", -1, 13)
        for key in ("enemies", "separated", "carried", "crewCarried"):
            integer(logistics.get(key), f"logistics.{key}", 0, 3 if key == "enemies" else 2)
        for key in ("ambushRemaining", "recoveryRemaining"):
            number(logistics.get(key), f"logistics.{key}")
            if logistics[key] < 0:
                raise ValueError(f"Negative logistics.{key}")
        for key in ("repairing", "supportRequested", "crewWorking"):
            flag(logistics, key)
    return data


def strict_json(payload):
    def reject_constant(value):
        raise ValueError(f"Invalid JSON constant: {value}")
    result = json.loads(payload, parse_constant=reject_constant)
    pending = [result]
    while pending:
        item = pending.pop()
        if isinstance(item, float) and not math.isfinite(item):
            raise ValueError("Non-finite JSON number")
        if isinstance(item, dict):
            pending.extend(item.values())
        elif isinstance(item, list):
            pending.extend(item)
    return result


class StateStore:
    def __init__(self, snapshot_path):
        self.path = snapshot_path
        self.data_path = snapshot_path.parent / "received-messages.json"
        self.lock = threading.RLock()
        self.signature = None
        self.snapshot = None
        self.pushed = None
        self.read_error = None
        self.events = []
        self.villages = {}
        if self.data_path.exists():
            try:
                data = strict_json(self.data_path.read_text(encoding="utf-8"))
                if not isinstance(data, dict) or not isinstance(data.get("events"), list) or not isinstance(data.get("villages"), dict):
                    raise ValueError("Invalid received-message history")
                if isinstance(data, dict):
                    for event in data.get("events", [])[-500:]:
                        self.validate_event(event)
                        self.events.append(event)
                    for key, value in data.get("villages", {}).items():
                        self.validate_village(value)
                        if key != value["villageId"]:
                            raise ValueError("Village key mismatch")
                        self.villages[key] = value
            except (OSError, ValueError, TypeError, KeyError, RecursionError) as error:
                print(f"[Monitor] Received-message history could not be loaded: {error}")
                self.events = []
                self.villages = {}

    def refresh(self):
        try:
            stat = self.path.stat()
            signature = (stat.st_mtime_ns, stat.st_size)
            if signature == self.signature:
                return
            if stat.st_size > MAX_SNAPSHOT_BYTES:
                raise ValueError("Snapshot exceeds 128 MiB")
            data = valid_snapshot(strict_json(self.path.read_text(encoding="utf-8")))
            self.snapshot = data
            self.signature = signature
            self.read_error = None
        except (OSError, ValueError, TypeError, RecursionError) as error:
            self.read_error = str(error)

    def view(self):
        with self.lock:
            self.refresh()
            candidates = [x for x in (self.snapshot, self.pushed) if x is not None]
            if not candidates:
                return {"available": False, "serverTimeMs": now_ms(), "stale": True,
                        "error": "Waiting for a game snapshot", "readError": self.read_error}
            original = max(candidates, key=lambda x: x["timestampMs"])
            state = copy.deepcopy(original)
            known = {row.get("id"): row for row in state["villages"]}
            for village_id, override in self.villages.items():
                target = known.get(village_id)
                if target is None:
                    target = {"id": village_id, "name": village_id, "kind": "external",
                              "atmosphere": "unknown", "npcCount": 0, "mobCount": 0,
                              "houses": None, "loaded": False}
                    state["villages"].append(target)
                target["classification"] = override["classification"]
                target["classificationSource"] = "json_message"
                if override.get("name"):
                    target["name"] = override["name"]
                if override.get("atmosphere"):
                    target["atmosphere"] = override["atmosphere"]
                    target["atmosphereSource"] = "json_message"
            state["events"] = sorted(state["events"] + copy.deepcopy(self.events),
                                      key=lambda x: x.get("timestampMs", 0), reverse=True)[:756]
            current = now_ms()
            state.update(available=True, serverTimeMs=current,
                         ageMs=max(0, current - state["timestampMs"]),
                         stale=current - state["timestampMs"] > 5000,
                         readError=self.read_error)
            # Regions and external annotations must not inflate the actual settlement count.
            state["counts"]["villages"] = sum(row.get("kind") in ("camp", "settlement") for row in state["villages"])
            state["counts"]["areas"] = len(state["villages"])
            return state

    @staticmethod
    def validate_event(data):
        if not isinstance(data, dict):
            raise ValueError("Expected event object")
        text(data.get("type"), "event type", 64)
        text(data.get("message"), "message", 2000)
        for key in ("villageId", "subjectId"):
            if key in data:
                text(data[key], key, 128, required=False)
        if data.get("status", "unverified") not in ("unverified", "confirmed", "dismissed"):
            raise ValueError("status must be unverified, confirmed or dismissed")
        if "timestampMs" in data:
            value = data["timestampMs"]
            if isinstance(value, bool) or not isinstance(value, int) or value < 0:
                raise ValueError("Invalid event timestampMs")

    @staticmethod
    def validate_village(data):
        if not isinstance(data, dict):
            raise ValueError("Expected village object")
        text(data.get("villageId"), "villageId", 128)
        if data.get("classification") not in ("unclassified", "pirate", "benevolent", "hostile", "neutral"):
            raise ValueError("Invalid village classification")
        if "name" in data:
            text(data["name"], "name", 200)
        if "atmosphere" in data and data["atmosphere"] not in ("unknown", "calm", "grieving", "resolute", "threatened", "fearful", "celebrating"):
            raise ValueError("Invalid atmosphere")

    def persist(self, events, villages):
        self.data_path.parent.mkdir(parents=True, exist_ok=True)
        temporary = self.data_path.with_suffix(".tmp")
        with temporary.open("w", encoding="utf-8") as output:
            json.dump({"schemaVersion": 1, "events": events, "villages": villages}, output, ensure_ascii=False)
        os.replace(temporary, self.data_path)

    def receive(self, envelope):
        if not isinstance(envelope, dict):
            raise ValueError("Expected JSON message object")
        kind = envelope.get("kind")
        payload = envelope.get("data")
        with self.lock:
            if kind == "snapshot":
                self.pushed = valid_snapshot(payload)
                return {"accepted": True, "kind": kind, "sequence": payload["sequence"]}
            if kind == "event":
                self.validate_event(payload)
                event = {key: payload[key] for key in ("type", "message", "villageId", "subjectId", "status", "timestampMs") if key in payload}
                event.update(id="external/" + uuid.uuid4().hex, source="json_message")
                event.setdefault("status", "unverified")
                event.setdefault("timestampMs", now_ms())
                events = (self.events + [event])[-500:]
                self.persist(events, self.villages)
                self.events = events
                return {"accepted": True, "kind": kind, "id": event["id"]}
            if kind == "village":
                self.validate_village(payload)
                villages = copy.deepcopy(self.villages)
                villages[payload["villageId"]] = {key: payload[key] for key in ("villageId", "classification", "name", "atmosphere") if key in payload}
                if len(villages) > 10000:
                    raise ValueError("Village annotation limit reached")
                self.persist(self.events, villages)
                self.villages = villages
                return {"accepted": True, "kind": kind, "id": payload["villageId"]}
            raise ValueError("kind must be event, village or snapshot")


class Handler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def allowed_request(self):
        allowed = {f"127.0.0.1:{self.server.server_port}", f"localhost:{self.server.server_port}"}
        if self.headers.get("Host") not in allowed:
            self.close_connection = True
            self.respond(403, {"error": "Local host required"})
            return False
        origin = self.headers.get("Origin")
        if origin and origin not in {f"http://{host}" for host in allowed}:
            self.close_connection = True
            self.respond(403, {"error": "Same-origin request required"})
            return False
        return True

    def respond(self, status, body, content_type="application/json; charset=utf-8"):
        if isinstance(body, (dict, list)):
            body = json.dumps(body, ensure_ascii=False, allow_nan=False).encode("utf-8")
        self.send_response(status)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.send_header("X-Content-Type-Options", "nosniff")
        self.send_header("Content-Security-Policy", "default-src 'self'; script-src 'self'; style-src 'self'; connect-src 'self'; frame-ancestors 'none'")
        self.end_headers()
        try:
            self.wfile.write(body)
        except (BrokenPipeError, ConnectionResetError):
            pass

    def do_GET(self):
        if not self.allowed_request():
            return
        path = urlsplit(self.path).path
        if path == "/favicon.ico":
            self.respond(204, b"")
            return
        if path == "/api/state":
            self.respond(200, self.server.store.view())
            return
        assets = {"/": ("index.html", "text/html"), "/index.html": ("index.html", "text/html"),
                  "/app.js": ("app.js", "text/javascript"), "/style.css": ("style.css", "text/css")}
        if path not in assets:
            self.respond(404, {"error": "Not found"})
            return
        filename, mime = assets[path]
        try:
            self.respond(200, (ASSETS / filename).read_bytes(), mime + "; charset=utf-8")
        except OSError:
            self.respond(500, {"error": "Dashboard assets are missing"})

    def do_POST(self):
        if not self.allowed_request():
            return
        if urlsplit(self.path).path != "/api/messages":
            self.respond(404, {"error": "Not found"})
            self.close_connection = True
            return
        try:
            if self.headers.get("Transfer-Encoding"):
                raise ValueError("Chunked requests are unsupported")
            if self.headers.get_content_type() != "application/json":
                raise ValueError("Content-Type must be application/json")
            length = int(self.headers.get("Content-Length", "0"))
            if length <= 0 or length > MAX_MESSAGE_BYTES:
                raise ValueError("Message size must be 1 byte..2 MiB")
            self.connection.settimeout(10)
            payload = self.rfile.read(length)
            if len(payload) != length:
                raise ValueError("Incomplete request body")
            self.respond(200, self.server.store.receive(strict_json(payload)))
        except (ValueError, TypeError, UnicodeError, TimeoutError, RecursionError) as error:
            self.respond(400, {"error": str(error)})
            self.close_connection = True
        except OSError:
            self.respond(500, {"error": "Could not save received messages"})
            self.close_connection = True

    def log_message(self, fmt, *args):
        # Polling is intentionally quiet. Startup and errors stay visible.
        if len(args) > 1 and str(args[1]).startswith(("4", "5")):
            super().log_message(fmt, *args)


def default_snapshot():
    candidates = [ROOT / folder / "Monitoring" / "snapshot.json" for folder in
                  ("Debug", "Release", "x64/Debug", "x64/Release", "SimpleGame/Debug", "SimpleGame/Release")]
    existing = [path for path in candidates if path.is_file()]
    if existing:
        return max(existing, key=lambda path: path.stat().st_mtime_ns)
    return candidates[0]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--snapshot", type=Path, help="Exact game Monitoring/snapshot.json path")
    parser.add_argument("--port", type=int, default=8765)
    args = parser.parse_args()
    if not 1 <= args.port <= 65535:
        parser.error("port must be 1..65535")
    snapshot = (args.snapshot or default_snapshot()).resolve()
    server = ThreadingHTTPServer(("127.0.0.1", args.port), Handler)
    server.daemon_threads = True
    server.store = StateStore(snapshot)
    print(f"[Monitor] http://127.0.0.1:{args.port}")
    print(f"[Monitor] Snapshot: {snapshot}")
    print("[Monitor] JSON messages: POST /api/messages | Stop: Ctrl+C")
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        server.server_close()


if __name__ == "__main__":
    main()
