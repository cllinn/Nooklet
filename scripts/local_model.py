"""Run Nooklet's local task model through a private loopback server."""

import hashlib
import json
import os
from pathlib import Path
import re
import secrets
import socket
import subprocess
import time
import urllib.request


ROOT = Path(__file__).resolve().parent.parent
MODEL = "Qwen3.5-2B-Q4_K_M.gguf"
MODEL_HASH = "aaf42c8b7c3cab2bf3d69c355048d4a0ee9973d48f16c731c0520ee914699223"
TEMPLATE_HASH = "273d8e0e683b885071fb17e08d71e5f2a5ddfb5309756181681de4f5a1822d80"


def add_model_options(parser):
    parser.add_argument("--inference-dir", type=Path,
                        default=Path(os.environ.get("NOOKLET_INFERENCE_DIR", ROOT / ".cache" / "mail-inference")))
    parser.add_argument("--server", type=Path)
    parser.add_argument("--device", help="llama-server --list-devices 显示的设备标识")
    parser.add_argument("--cpu", action="store_true")


def check_hash(path, expected):
    with path.open("rb") as handle:
        actual = hashlib.file_digest(handle, "sha256").hexdigest()
    if actual != expected:
        raise ValueError(f"SHA-256 校验失败: {path.name}")


def gpu_device(server):
    response = subprocess.run(
        [str(server.resolve()), "--list-devices"], capture_output=True, timeout=15,
        creationflags=subprocess.CREATE_NO_WINDOW,
    )
    listing = (response.stdout + response.stderr).decode("utf-8", errors="replace")
    devices = re.findall(r"^\s*((?:Vulkan|CUDA)\d+):[ \t]+([^\r\n]+)", listing, re.MULTILINE)
    if response.returncode or not devices:
        raise ValueError("未检测到推理 GPU，请检查显卡驱动或使用 --cpu")
    return next((key for key, name in devices if re.search(r"NVIDIA|Radeon RX|Intel.*Arc", name, re.I)),
                devices[0][0])


class LocalModel:
    def __init__(self, args, *, log_name="llama-server.log", cpu_fallback=False):
        self.args = args
        self.log_name = log_name
        self.cpu_fallback = cpu_fallback
        self.process = None
        self.log = None
        self.http = urllib.request.build_opener(urllib.request.ProxyHandler({}))
        self.token = secrets.token_urlsafe(32)

    def __enter__(self):
        return self

    def __exit__(self, *error):
        if self.process and self.process.poll() is None:
            self.process.terminate()
            try:
                self.process.wait(timeout=5)
            except subprocess.TimeoutExpired:
                self.process.kill()
                self.process.wait()
        if self.log:
            self.log.close()

    def request(self, route, payload=None, timeout=120):
        headers = {"Authorization": f"Bearer {self.token}", "Content-Type": "application/json"}
        data = json.dumps(payload, ensure_ascii=False).encode("utf-8") if payload is not None else None
        request = urllib.request.Request(self.endpoint + route, data=data, headers=headers)
        with self.http.open(request, timeout=timeout) as response:
            return json.load(response)

    def start(self):
        directory = self.args.inference_dir.resolve()
        model, template = directory / MODEL, directory / "chat_template.jinja"
        server = self.args.server or directory / "llama-b13435-vulkan" / "llama-server.exe"
        if not all(path.is_file() for path in (model, template, server)):
            raise ValueError("本地推理组件未安装，请运行 scripts\\setup-mail-inference.ps1。")
        check_hash(model, MODEL_HASH)
        check_hash(template, TEMPLATE_HASH)
        with socket.socket() as listener:
            listener.bind(("127.0.0.1", 0))
            port = listener.getsockname()[1]
        self.endpoint = f"http://127.0.0.1:{port}"
        cpu = self.args.cpu
        device = self.args.device or "none"
        if not cpu and not self.args.device:
            try:
                device = gpu_device(server)
            except (OSError, ValueError, subprocess.TimeoutExpired):
                if not self.cpu_fallback:
                    raise
                cpu = True
        log_path = directory / self.log_name
        self.log = log_path.open("wb")
        self.process = subprocess.Popen(
            [str(server.resolve()), "--model", str(model), "--host", "127.0.0.1",
             "--port", str(port), "--api-key", self.token, "--ctx-size", "4096",
             "--parallel", "1", "--batch-size", "256", "--ubatch-size", "128",
             "--offline", "--reasoning", "off", "--jinja", "--chat-template-file", str(template),
             "--device", "none" if cpu else device, "--n-gpu-layers", "0" if cpu else "999"],
            stdin=subprocess.DEVNULL, stdout=self.log, stderr=subprocess.STDOUT,
            creationflags=subprocess.CREATE_NO_WINDOW,
        )
        until = time.monotonic() + 90
        while time.monotonic() < until:
            if self.process.poll() is not None:
                break
            try:
                if self.request("/health", timeout=2).get("status") == "ok":
                    return
            except (OSError, ValueError):
                pass
            time.sleep(0.3)
        raise ValueError(f"本地模型未就绪，请查看 {log_path}")

    def complete(self, system, prompt, schema_name, schema, max_tokens):
        if not self.process:
            self.start()
        response = self.request("/v1/chat/completions", {
            "messages": [{"role": "system", "content": system}, {
                "role": "user", "content": json.dumps(prompt, ensure_ascii=False),
            }],
            "max_tokens": max_tokens, "temperature": 0,
            "chat_template_kwargs": {"enable_thinking": False},
            "response_format": {"type": "json_schema", "json_schema": {
                "name": schema_name, "strict": True, "schema": schema,
            }},
        })
        choice = response["choices"][0]
        if choice.get("finish_reason") != "stop":
            raise ValueError("模型未完整返回任务")
        return json.loads(choice["message"]["content"])
