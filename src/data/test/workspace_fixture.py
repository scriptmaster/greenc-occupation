"""Exercise the native workspace client using a temporary cache and loopback API."""

import base64
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
from threading import Thread


PROFILE = {
    "id": "native-fixture",
    "username": "softly-finch-174",
    "displayName": "Synthetic Native Profile",
    "email": "",
    "approved": True,
    "isAdmin": True,
    "roleIds": ["developer"],
    "permissions": {"editor": True, "devOps": False, "cloud": True},
}


class WorkspaceFixture(BaseHTTPRequestHandler):
    token = None
    profiles = [PROFILE.copy(), dict(PROFILE, id="pending-fixture", username="pending-otter-513",
                                    displayName="Waiting device", approved=False, isAdmin=False, roleIds=[])]
    roles = [{"id": "developer", "name": "Developer", "builtIn": True,
              "permissions": {"editor": True, "devOps": True, "cloud": True}}]
    tasks = [
        {"id": "task-1", "title": "Synthetic board task", "status": "todo",
         "description": "Native connection fixture", "sprintId": "sprint"},
        {"id": "task-2", "title": "Backlog", "status": "todo", "description": "", "sprintId": None},
    ]

    def log_message(self, *_args):
        pass

    def payload(self):
        return json.loads(self.rfile.read(int(self.headers["Content-Length"])))

    def respond(self, status, obj):
        body = json.dumps(obj).encode()
        self.send_response(status)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Content-Type", "application/json")
        self.end_headers()
        self.wfile.write(body)

    def authorized(self):
        return self.token is not None and self.headers.get("Authorization") == "Bearer " + self.token

    def do_GET(self):
        if self.path == "/occupation/api/health":
            self.respond(200, {"online": True})
        elif self.path == "/occupation/api/tasks" and self.authorized():
            self.respond(200, {
                "currentSprint": {"id": "sprint", "start": "2026-11-23", "end": "2026-12-07"},
                "tasks": self.tasks,
                "reports": [{"sprintId": "sprint", "start": "2026-11-23", "end": "2026-12-07",
                             "closed": 0, "deferred": 0, "remaining": 1}],
            })
        elif self.path == "/occupation/api/me" and self.authorized():
            self.respond(200, self.profiles[0])
        elif self.path == "/occupation/api/roles" and self.authorized():
            self.respond(200, self.roles)
        elif self.path == "/occupation/api/devices" and self.authorized():
            self.respond(200, self.profiles)
        elif self.path == "/occupation/api/engage" and self.authorized():
            self.respond(200, {"channels": [
                {"id": "whatsapp", "label": "WhatsApp", "url": "https://web.whatsapp.com/",
                 "domains": ["whatsapp.com"], "enabled": True},
                {"id": "linkedin", "label": "LinkedIn", "url": "https://www.linkedin.com/",
                 "domains": ["linkedin.com"], "enabled": False},
            ]})
        else:
            self.respond(404, {"error": "Unknown fixture route"})

    def do_POST(self):
        if self.path == "/occupation/api/enroll":
            body = self.payload()
            token = body["token"]
            assert len(base64.urlsafe_b64decode(token + "=")) == 32
            assert body["deviceName"] and body["windowsUser"]
            type(self).token = token
            self.respond(201, PROFILE)
        elif self.path == "/occupation/api/presence" and self.authorized():
            self.respond(200, self.profiles[0])
        elif self.path == "/occupation/api/tasks" and self.authorized():
            body = self.payload()
            assert body == {"title": 'Native "backlog"', "description": "Next\nstep", "backlog": True}
            item = {"id": "task-3", "title": body["title"], "description": body["description"],
                    "sprintId": None, "status": "todo"}
            self.tasks.append(item)
            self.respond(201, item)
        elif self.path == "/occupation/api/roles" and self.authorized():
            body = self.payload()
            assert body == {"name": "Native operators",
                            "permissions": {"editor": True, "devOps": True, "cloud": False}}
            role = dict(body, id="native-role", builtIn=False)
            self.roles.append(role)
            self.respond(201, role)
        elif self.path == "/occupation/api/devices/pending-fixture/approve" and self.authorized():
            self.profiles[1]["approved"] = True
            self.respond(200, self.profiles[1])
        else:
            self.respond(401, {"error": "Unknown fixture installation"})

    def do_PATCH(self):
        if self.path == "/occupation/api/tasks/task-1" and self.authorized():
            body = self.payload()
            if "title" in body:
                assert body == {"title": "Edited board task", "description": "Updated", "status": "in_review",
                                "backlog": False}
                self.tasks[0].update(title=body["title"], description=body["description"])
            else:
                assert body == {"status": "in_review"}
            self.tasks[0]["status"] = "in_review"
            self.respond(200, self.tasks[0])
        elif self.path == "/occupation/api/me" and self.authorized():
            patch = self.payload()
            assert patch == {"displayName": "Edited fixture name", "email": "fixture@example.test"}
            self.profiles[0].update(patch)
            self.respond(200, self.profiles[0])
        elif self.path == "/occupation/api/roles/native-role" and self.authorized():
            body = self.payload()
            assert body == {"name": "Updated operators",
                            "permissions": {"editor": False, "devOps": True, "cloud": True}}
            self.roles[1].update(body)
            self.respond(200, self.roles[1])
        elif self.path == "/occupation/api/devices/pending-fixture/roles" and self.authorized():
            body = self.payload()
            assert body == {"roleIds": ["native-role"]}
            self.profiles[1].update(body, permissions=self.roles[1]["permissions"])
            self.respond(200, self.profiles[1])
        elif self.path == "/occupation/api/devices/pending-fixture" and self.authorized():
            body = self.payload()
            assert body == {"username": "renamed-otter-513"}
            self.profiles[1].update(body)
            self.respond(200, self.profiles[1])
        else:
            self.respond(401, {"error": "Unknown fixture installation"})


def main(binary, dialog=None):
    with tempfile.TemporaryDirectory(prefix="occupation-native-", dir=Path(binary).resolve().parent) as folder:
        fixture = ThreadingHTTPServer(("127.0.0.1", 0), WorkspaceFixture)
        worker = Thread(target=fixture.serve_forever, daemon=True)
        worker.start()
        environment = dict(os.environ, OCCUPATION_DATA_DIR=folder,
                           OCCUPATION_API_URL=f"http://127.0.0.1:{fixture.server_port}/occupation/api/")
        try:
            subprocess.run([binary, "online"], env=environment, check=True, timeout=30)
            if dialog is not None:
                subprocess.run([dialog], env=environment, check=True, timeout=30)
        finally:
            fixture.shutdown()
            worker.join()
            fixture.server_close()

        files = tuple(Path(folder).glob("*"))
        assert len(files) == 3
        assert all(b"Synthetic board task" not in file.read_bytes() for file in files)
        subprocess.run([binary, "offline"], env=environment, check=True, timeout=30)


if __name__ == "__main__":
    main(*sys.argv[1:])
