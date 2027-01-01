"""Publish a version to this repository's vcpkg Git registry branch."""
import base64
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile
import urllib.request

repo = os.environ["GITHUB_REPOSITORY"]
tag = os.environ["GITHUB_REF_NAME"]
if not re.fullmatch(r"[A-Za-z0-9_-]+/[A-Za-z0-9_.-]+", repo) or not re.fullmatch(r"v\d+\.\d+\.\d+", tag):
    raise SystemExit("vcpkg releases require a repository and stable vX.Y.Z tag")
version = tag[1:]
port = "kivo-cpp"
commit = subprocess.check_output(["git", "rev-parse", "HEAD"], text=True).strip()
digest = hashlib.sha512()
with urllib.request.urlopen(f"https://github.com/{repo}/archive/{commit}.tar.gz") as archive:
    for chunk in iter(lambda: archive.read(1024 * 1024), b""):
        digest.update(chunk)
token = os.environ["GH_TOKEN"]
auth = base64.b64encode(("x-access-token:" + token).encode()).decode()
env = dict(os.environ, GIT_CONFIG_COUNT="1", GIT_CONFIG_KEY_0="http.https://github.com/.extraheader",
           GIT_CONFIG_VALUE_0="AUTHORIZATION: basic " + auth, GIT_TERMINAL_PROMPT="0")

def git(*args, cwd=None):
    return subprocess.check_output(["git", *args], cwd=cwd, env=env, text=True).strip()

with tempfile.TemporaryDirectory(prefix="kivo-vcpkg-") as tmp:
    root = Path(tmp)
    git("init", "-b", "registry", cwd=root)
    git("remote", "add", "origin", f"https://github.com/{repo}.git", cwd=root)
    if git("ls-remote", "--heads", "origin", "refs/heads/registry", cwd=root):
        git("fetch", "--depth=1", "origin", "refs/heads/registry", cwd=root)
        git("checkout", "-B", "registry", "FETCH_HEAD", cwd=root)
    dest = root / "ports" / port
    dest.mkdir(parents=True, exist_ok=True)
    template = Path(".ci/vcpkg/portfile.cmake.in").read_text(encoding="utf8")
    for key, value in {"REPOSITORY": repo, "COMMIT": commit, "SHA512": digest.hexdigest()}.items():
        template = template.replace("@" + key + "@", value)
    (dest / "portfile.cmake").write_text(template, encoding="utf8")
    manifest = json.loads(Path(".ci/vcpkg/vcpkg.json").read_text(encoding="utf8"))
    manifest["version-string"] = version
    (dest / "vcpkg.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf8")
    git("add", f"ports/{port}", cwd=root)
    tree = git("write-tree", cwd=root)
    port_tree = git("rev-parse", f"{tree}:ports/{port}", cwd=root)
    versions = root / "versions" / (port[0] + "-") / (port + ".json")
    versions.parent.mkdir(parents=True, exist_ok=True)
    data = json.loads(versions.read_text(encoding="utf8")) if versions.exists() else {"versions": []}
    entry = {"version-string": version, "port-version": 0, "git-tree": port_tree}
    existing = next((v for v in data["versions"] if v["version-string"] == version), None)
    if existing and existing != entry:
        raise SystemExit("An existing registry version cannot be replaced")
    if not existing:
        data["versions"].insert(0, entry)
    versions.write_text(json.dumps(data, indent=2) + "\n", encoding="utf8")
    baseline = root / "versions/baseline.json"
    base = json.loads(baseline.read_text(encoding="utf8")) if baseline.exists() else {"default": {}}
    old = base["default"].get(port, {}).get("baseline", "0.0.0")
    if tuple(map(int, version.split("."))) >= tuple(map(int, old.split("."))):
        base["default"][port] = {"baseline": version, "port-version": 0}
    baseline.write_text(json.dumps(base, indent=2) + "\n", encoding="utf8")
    git("add", "versions", cwd=root)
    if not git("diff", "--cached", "--name-only", cwd=root):
        print("Registry already contains this version")
        raise SystemExit(0)
    git("config", "user.name", "github-actions[bot]", cwd=root)
    git("config", "user.email", "41898282+github-actions[bot]@users.noreply.github.com", cwd=root)
    git("commit", "-m", f"Publish {port} {version}", cwd=root)
    git("push", "origin", "HEAD:refs/heads/registry", cwd=root)
