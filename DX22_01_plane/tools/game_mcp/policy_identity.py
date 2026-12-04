"""Identify the Python policy loaded by this server, independently of game balance."""
from __future__ import annotations

import hashlib
import marshal
import sys
import types
from pathlib import Path


def capture_policy_identity():
    root = Path(__file__).resolve().parent
    modules = []
    for name, module in sorted(tuple(sys.modules.items())):
        if name.startswith("test_"):
            continue
        path = getattr(module, "__file__", None)
        if not path:
            continue
        path = Path(path).resolve()
        if path.parent != root or path.suffix != ".py":
            continue
        code = hashlib.sha256()
        for key, value in sorted(vars(module).items()):
            if isinstance(value, types.FunctionType) and value.__module__ == name:
                code.update(key.encode("utf-8"))
                code.update(marshal.dumps(value.__code__))
        modules.append({"module": name, "path": str(path),
                        "source_sha256": hashlib.sha256(path.read_bytes()).hexdigest(),
                        "loaded_function_code_sha256": code.hexdigest()})
    data = root / "build_profiles.json"
    profile_hash = hashlib.sha256(data.read_bytes()).hexdigest()
    data_files = [{"path": str(root / name), "sha256": hashlib.sha256((root / name).read_bytes()).hexdigest()}
                  for name in ('build_profiles.json', 'player_profiles.json', 'recovery_risk_reference.json')
                  if (root / name).is_file()]
    overall = hashlib.sha256()
    for module in modules:
        overall.update(module["module"].encode("utf-8"))
        overall.update(module["source_sha256"].encode("ascii"))
    overall.update(profile_hash.encode("ascii"))
    for item in data_files:
        overall.update(Path(item['path']).name.encode('utf-8'))
        overall.update(item['sha256'].encode('ascii'))
    return {"policy_sha256": overall.hexdigest(), "modules": modules,
            "model_version": getattr(sys.modules.get("build_shot_evaluator"), "MODEL_VERSION", None),
            "strategy_version": getattr(sys.modules.get("build_decision"), "DECISION_MODEL_VERSION", None),
            "build_profiles_path": str(data), "build_profiles_sha256": profile_hash,
            "data_files": data_files,
            "captured_at": "server_creation", "python_version": sys.version.split()[0]}
