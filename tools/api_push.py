#!/usr/bin/env python3
"""api_push.py -- push the working tree to GitHub over the REST API.

`git push` over smart HTTP keeps timing out on this network while
api.github.com answers fine, so the commit is assembled server-side instead:
one blob per changed file, a tree over the remote head's tree, a commit, and
the ref moved.

    python3 tools/api_push.py <repo> <branch> <base_sha> <message>
                              [--delete PATH ...]

Paths that no longer exist in the working tree are removed from the tree.
"""
import base64
import json
import os
import subprocess
import sys
import urllib.request

API = "https://api.github.com"


def token():
    out = subprocess.check_output(
        [r"C:\Program Files\GitHub CLI\gh.exe", "auth", "token"], text=True).strip()
    return out


class Gh:
    def __init__(self, tok):
        self.tok = tok

    def call(self, method, path, body=None):
        url = API + path
        data = json.dumps(body).encode() if body is not None else None
        req = urllib.request.Request(url, data=data, method=method)
        req.add_header("Authorization", "token " + self.tok)
        req.add_header("User-Agent", "rsv-port")
        req.add_header("Accept", "application/vnd.github+json")
        if data:
            req.add_header("Content-Type", "application/json")
        with urllib.request.urlopen(req, timeout=120, context=_ctx()) as r:
            return json.loads(r.read().decode())


def _ctx():
    import ssl
    c = ssl.create_default_context()
    c.check_hostname = False
    c.verify_mode = ssl.CERT_NONE
    return c


def main():
    repo, branch, base, message = sys.argv[1:5]
    files = []
    args = sys.argv[5:]
    while args:
        a = args.pop(0)
        if a == "--file":
            files.append(args.pop(0))
    gh = Gh(token())

    if files:
        changed = files
    else:
        try:
            changed = subprocess.check_output(
                ["git", "diff", "--name-only", base, "HEAD"], text=True).splitlines()
        except subprocess.CalledProcessError:
            sys.exit("the base commit is not in this clone; pass --file PATH")
    changed = [p for p in changed if p.strip()]

    entries = []
    for path in changed:
        if not os.path.exists(path):
            entries.append({"path": path, "mode": "100644", "type": "blob", "sha": None})
            continue
        with open(path, "rb") as f:
            content = base64.b64encode(f.read()).decode()
        blob = gh.call("POST", f"/repos/{repo}/git/blobs",
                       {"content": content, "encoding": "base64"})
        entries.append({"path": path, "mode": "100644", "type": "blob", "sha": blob["sha"]})
        print("blob", path, blob["sha"][:8])

    tree = gh.call("POST", f"/repos/{repo}/git/trees",
                   {"base_tree": gh.call("GET", f"/repos/{repo}/git/commits/{base}")["tree"]["sha"],
                    "tree": entries})
    print("tree", tree["sha"][:8])

    commit = gh.call("POST", f"/repos/{repo}/git/commits",
                     {"message": message, "tree": tree["sha"], "parents": [base]})
    print("commit", commit["sha"])

    gh.call("PATCH", f"/repos/{repo}/git/refs/heads/{branch}", {"sha": commit["sha"], "force": True})
    print("ref heads/%s -> %s" % (branch, commit["sha"]))


if __name__ == "__main__":
    main()
