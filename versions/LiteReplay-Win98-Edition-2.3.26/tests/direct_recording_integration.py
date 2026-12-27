"""Run the real-time packet writer and decode its files with the bundled editor."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

executable = Path(sys.argv[1]).resolve()
runtime = Path(__file__).resolve().parents[1] / "bin" / "windows-x64"
ffprobe = runtime / "editor-tools" / "ffprobe.exe"
ffmpeg = runtime / "editor-tools" / "ffmpeg.exe"
environment = dict(os.environ, PATH=str(runtime) + os.pathsep + os.environ["PATH"])

with tempfile.TemporaryDirectory(prefix="lite-direct-") as directory:
    subprocess.run([executable, ".", runtime / "editor-tools"], env=environment, cwd=directory, check=True)
    recordings = sorted(path for path in Path(directory).glob("*_Recording_*") if path.suffix in {".mp4", ".mkv"})
    assert {path.suffix for path in recordings} == {".mp4", ".mkv"}
    assert len(recordings) == 2
    for path in recordings:
        probe = subprocess.check_output([
            ffprobe, "-v", "error", "-count_frames", "-show_format", "-show_streams", "-of", "json", path
        ])
        info = json.loads(probe)
        assert abs(float(info["format"]["duration"]) - 19.2) < .002
        assert [(s["codec_type"], int(s["nb_read_frames"])) for s in info["streams"]] == [
            ("video", 192), ("audio", 900)
        ]
        assert all(abs(float(s["start_time"])) < .002 for s in info["streams"])
        # The packaged editor has no null muxer. Decode and encode both tracks with
        # the same MPEG-4/AAC encoders offered by its compatibility export option.
        subprocess.run([
            ffmpeg, "-v", "error", "-xerror", "-i", path, "-map", "0:v", "-map", "0:a",
            "-c:v", "mpeg4", "-c:a", "aac", "-y", Path(directory) / "decoded.mp4"
        ], check=True)
    print("PASS: both 19.2-second containers decode, with 192 video and 900 audio frames each")
