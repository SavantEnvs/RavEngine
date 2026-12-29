#!/usr/bin/env python3
"""Prove mayhem/harnesses/rve_parsers.hpp is a verbatim copy: each function body in the header must equal
(whitespace-normalised) the body of the same function in the engine source on the pinned upstream commit.
Usage: check_verbatim.py <repo root>.  Prints 'verbatim <name> ok' / 'verbatim <name> MISMATCH'; exit 1 on any mismatch."""
import re, sys

root = sys.argv[1]
hpp = open(f"{root}/mayhem/harnesses/rve_parsers.hpp").read()

def body(text, start_re):
    m = re.search(start_re, text)
    if not m:
        return None
    i = text.index("{", m.end())
    depth = 0
    for j in range(i, len(text)):
        depth += text[j] == "{"
        depth -= text[j] == "}"
        if depth == 0:
            return " ".join(text[i : j + 1].split())
    return None

CHECKS = [
    ("DeserializeMeshFromMemory", "src/MeshAsset.cpp", r"DeserializeMeshFromMemory\(const std::span<uint8_t> mem\)"),
    ("DeserializeSkeleton", "src/SkeletonAsset.cpp", r"SkeletonData DeserializeSkeleton\(std::span<uint8_t> binaryData\)"),
    ("ReadBytesFromMem", "src/AnimationAsset.cpp", r"T ReadBytesFromMem\(uint8_t\*& fp\)"),
    ("ReadNFromMem", "src/AnimationAsset.cpp", r"void ReadNFromMem\(uint8_t\*& fp, T\* dest, uint32_t count\)"),
    ("DeserializeJointAnimation", "src/AnimationAsset.cpp", r"JointAnimation DeserializeJointAnimation\(const std::span<uint8_t> data\)"),
]
bad = 0
for name, path, sig in CHECKS:
    a = body(open(f"{root}/{path}").read(), sig)
    b = body(hpp, sig)
    ok = a is not None and a == b
    bad += not ok
    print(f"verbatim {name} {'ok' if ok else 'MISMATCH'}")
sys.exit(1 if bad else 0)
