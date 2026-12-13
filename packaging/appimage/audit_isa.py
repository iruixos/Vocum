"""Verify the linked Vocum machine code against the original x86-64 ISA."""

import os
from pathlib import Path
import re
import subprocess
import sys


LEGACY_PREFIXES = bytes.fromhex("f0 f2 f3 2e 36 3e 26 64 65 66 67") + bytes(range(0x40, 0x50))
ENDBR64 = bytes.fromhex("f3 0f 1e fa")


def check_baseline_code(path: Path) -> int:
    """Return the instruction count, or stop the build on incomplete or non-baseline code."""
    path = Path(path)
    env = dict(os.environ, LC_ALL="C")
    dump = subprocess.check_output(
        ["objdump", "-h", "-d", "-w", "-z", "-M", "att", "--", str(path)],
        text=True, env=env,
    )
    if not re.search(r"file format elf64-x86-64$", dump, re.M):
        raise SystemExit(f"{path}: expected an x86-64 ELF")

    # -w puts the section flags on the header line; -z also decodes zero padding.
    sections = {}
    for row in dump.splitlines():
        fields = row.split()
        if len(fields) >= 8 and fields[0].isdigit() and "CODE" in {v.rstrip(",") for v in fields[7:]}:
            name, size, address = fields[1:4]
            if int(size, 16):
                sections[name] = (int(address, 16), int(address, 16) + int(size, 16))

    instructions = []
    locations = []
    position = {name: start for name, (start, _) in sections.items()}
    section = None
    for row in dump.splitlines():
        header = re.fullmatch(r"Disassembly of section (.+):", row)
        if header:
            section = header[1]
            continue
        if section is None or not row.strip() or re.fullmatch(r"[0-9a-f]+ <.*>:", row):
            continue
        fields = row.strip().split("\t")
        if section not in sections or len(fields) != 3:
            raise SystemExit(f"{path}: unexpected disassembly line: {row}")
        address = int(fields[0].removesuffix(":"), 16)
        code = bytes.fromhex(fields[1])
        assembly = fields[2].partition("#")[0].partition("<")[0].strip()
        where = f"{path}:{section}+0x{address - sections[section][0]:x}"
        if address != position[section] or not 1 <= len(code) <= 15:
            raise SystemExit(f"{where}: incomplete instruction stream")
        position[section] += len(code)
        if not assembly or assembly.startswith((".", "(")):
            raise SystemExit(f"{where}: unrecognized instruction {code.hex(' ')}")

        # GAS may choose a legacy encoding when a newer prefix represents the
        # same mnemonic. Reject VEX, EVEX, REX2 and XOP in the original bytes.
        opcode = code.lstrip(LEGACY_PREFIXES)
        if not opcode or opcode[0] in (0xc4, 0xc5, 0x62, 0xd5) or (
            opcode[0] == 0x8f and len(opcode) > 1 and (opcode[1] & 0x1f) >= 8
        ):
            raise SystemExit(f"{where}: unsupported encoding {code.hex(' ')} ({assembly})")

        if code == ENDBR64 and assembly == "endbr64":
            # This exact CET landing pad executes as a NOP on pre-CET processors.
            assembly = "nop"
        # Disassemblers spell the redundant 0x66 prefixes in alignment NOPs
        # explicitly. GAS emits its own when it encodes the operand size.
        assembly = re.sub(r"^(?:data16 )+(?=(?:cs )?nop[wql]?\b)", "", assembly)
        # Direct branches get a local target so GAS can validate the operation
        # independently of the original load address and branch displacement.
        assembly = re.sub(r"^((?:j\w+|call)\s+)[0-9a-f]+$", r"\1.", assembly)
        instructions.append(assembly)
        locations.append(where)

    if not instructions or any(position[name] != end for name, (_, end) in sections.items()):
        raise SystemExit(f"{path}: disassembly did not cover every executable section")
    result = subprocess.run(
        ["as", "--64", "-march=generic64", "--fatal-warnings", "-o", os.devnull, "-"],
        input="\n".join(instructions) + "\n", text=True, capture_output=True, env=env,
    )
    if result.returncode:
        error = re.search(r"\{standard input\}:(\d+): (.+)", result.stderr)
        if error and 1 <= int(error[1]) <= len(instructions):
            i = int(error[1]) - 1
            raise SystemExit(f"{locations[i]}: {instructions[i]}: {error[2]}")
        raise SystemExit(f"{path}: baseline assembly failed: {result.stderr.strip()}")
    return len(instructions)


if __name__ == "__main__":
    if not sys.argv[1:]:
        raise SystemExit(f"Usage: {sys.argv[0]} ELF [ELF ...]")
    for filename in sys.argv[1:]:
        print(f"{filename}: verified {check_baseline_code(Path(filename))} instructions")
