"""Exercise the workflow's release shell blocks offline, including interrupted uploads."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

import yaml


def main():
    root = Path(__file__).resolve().parents[1]
    workflow = yaml.safe_load((root / ".github/workflows/build-android.yml").read_text())
    build = workflow["jobs"]["build-android-arm64"]["steps"]
    resolve = next(step["run"] for step in build if step.get("id") == "ver")
    publish = next(step["run"] for step in workflow["jobs"]["publish-release"]["steps"]
                   if "gh release create" in step.get("run", ""))
    tag = "v9.9.9"
    required = (["blood-android-arm64", f"blood-std-src-{tag}.tar.gz", f"blood-extras-{tag}.tar.gz"]
                if workflow["concurrency"]["group"] == "build-android"
                else ["blood-browser-android-arm64"])
    with tempfile.TemporaryDirectory(prefix="release-test-") as temp:
        work = Path(temp)
        commands = work / "bin"
        commands.mkdir()
        state_file = work / "state.json"
        stub = commands / "gh"
        stub.write_text(f"#!{sys.executable}\n" + '''import json, os, pathlib, subprocess, sys
args = sys.argv[1:]
path = pathlib.Path(os.environ["TEST_RELEASE_STATE"])
state = json.loads(path.read_text())
action = " ".join(args[:2])
if args[0] == "api":
    print("v9.9.9")
    sys.exit(0)
if action == "release view":
    if state.get("view_error"):
        print("synthetic permission or connection error", file=sys.stderr)
        sys.exit(1)
    if not state.get("exists"):
        print("release not found", file=sys.stderr)
        sys.exit(1)
    if "--json" in args:
        data = {"isDraft": state.get("draft", False), "assets": [
            {"name": name, "size": size} for name, size in state["assets"].items()]}
        query = args[args.index("--jq") + 1]
        result = subprocess.run([os.environ["TEST_RELEASE_JQ"], "-r", query],
                                input=json.dumps(data), text=True, capture_output=True)
        print(result.stdout, end="")
        sys.exit(result.returncode)
    sys.exit(0)
if action == "release create":
    state["exists"] = True
    state["draft"] = "--draft" in args
elif action == "release edit":
    if "--draft=true" in args:
        state["draft"] = True
    if "--draft=false" in args:
        if "SHA256SUMS.txt" not in state["assets"]:
            raise SystemExit("Attempted publication without checksums")
        state["draft"] = False
elif action != "release upload":
    raise SystemExit("Unexpected gh command: " + action)
if action in ("release create", "release upload"):
    options_with_values = ("--repo", "--title", "--notes-file", "--target", "--discussion-category", "--notes")
    skip_next = False
    for arg in args:
        if skip_next:
            skip_next = False
            continue
        if arg in options_with_values:
            skip_next = True
            continue
        if arg.startswith("--"):
            continue
        asset = pathlib.Path(arg)
        if asset.is_file():
            if state.get("fail_checksum") and asset.name == "SHA256SUMS.txt":
                path.write_text(json.dumps(state))
                print("synthetic checksum upload outage", file=sys.stderr)
                sys.exit(1)
            state["assets"][asset.name] = asset.stat().st_size
path.write_text(json.dumps(state))
''')
        stub.chmod(0o700)
        upload = work / "artifact/upload"
        upload.mkdir(parents=True)
        meta = work / "artifact/meta"
        meta.mkdir()
        (meta / "RELEASE_NOTES.md").write_text("Synthetic release notes\n")
        for name in required:
            (upload / name).write_text("Synthetic non-executable asset\n")
        manifest = "".join(subprocess.check_output(["sha256sum", name], cwd=upload, text=True)
                           for name in required)
        (upload / "SHA256SUMS.txt").write_text(manifest)
        all_assets = {path.name: path.stat().st_size for path in upload.iterdir()}
        env = dict(os.environ, PATH=str(commands) + os.pathsep + os.environ["PATH"],
                   TEST_RELEASE_STATE=str(state_file), TEST_RELEASE_JQ=shutil.which("jq") or "jq",
                   TAG=tag, REPO="synthetic/repository", TARGET_REPO="synthetic/repository",
                   REQ_VER="latest", EVENT_NAME="schedule", GITHUB_WORKSPACE=str(work),
                   RUNNER_TEMP=str(work), GITHUB_OUTPUT=str(work / "outputs"), GH_TOKEN="synthetic")

        def check_skip(state, expected):
            state_file.write_text(json.dumps(state))
            (work / "outputs").write_text("")
            result = subprocess.run(["bash", "-c", resolve], cwd=work, env=env,
                                    capture_output=True, text=True)
            assert result.returncode == 0, result.stderr
            assert f"skip={str(expected).lower()}" in (work / "outputs").read_text(), result.stdout

        check_skip({"exists": False, "assets": {}}, False)
        check_skip({"exists": True, "draft": False, "assets": all_assets}, True)
        check_skip({"exists": True, "draft": True, "assets": all_assets}, False)
        for name in all_assets:
            missing = dict(all_assets)
            del missing[name]
            check_skip({"exists": True, "assets": missing}, False)
            empty = dict(all_assets, **{name: 0})
            check_skip({"exists": True, "assets": empty}, False)
        state_file.write_text(json.dumps({"view_error": True}))
        result = subprocess.run(["bash", "-c", resolve], cwd=work, env=env, capture_output=True)
        assert result.returncode != 0, "Release lookup errors were silently ignored"

        # Both first publication and replacement of an existing public release
        # must remain draft after an outage, then publish on a successful retry.
        for exists in (False, True):
            state_file.write_text(json.dumps({"exists": exists, "draft": False,
                                             "assets": {}, "fail_checksum": True}))
            result = subprocess.run(["bash", "-c", publish], cwd=work, env=env,
                                    capture_output=True, text=True)
            assert result.returncode != 0, "Checksum outage did not fail publication"
            state = json.loads(state_file.read_text())
            assert state["exists"] and state["draft"], "Incomplete release became public"
            check_skip(state, False)
            state["fail_checksum"] = False
            state_file.write_text(json.dumps(state))
            result = subprocess.run(["bash", "-c", publish], cwd=work, env=env,
                                    capture_output=True, text=True)
            assert result.returncode == 0, result.stderr
            state = json.loads(state_file.read_text())
            assert not state["draft"] and state["assets"] == all_assets
            check_skip(state, True)
        print("Release checks: complete-only skip, lookup errors, interrupted publication, and repair passed")


if __name__ == "__main__":
    main()
