#!/usr/bin/env python3
"""Makes the files that Mulciber's updater trusts. Needs only Python 3.10 or later.

    sign_update.py new-key <key file>           makes a key, locked with a passphrase
    sign_update.py public-key <key file>        shows the public half again
    sign_update.py describe <folder> <notes>    writes update.json; the workflow does this
    sign_update.py sign <folder> <key file>     checks the folder's packages and signs update.json

Keep the key file and its passphrase off GitHub and off line, with a backup. Whoever has both can send
software to every user. The signature is Ed25519, as in RFC 8032, whose sample code this follows.
"""

import argparse
import getpass
import hashlib
import hmac
import json
import pathlib
import re
import secrets
import sys

FORMAT = 1
PACKAGE = re.compile(r"Mulciber-(\d+\.\d+\.\d+)-(windows-x64)\.(exe|zip)")
KINDS = {"exe": "installer", "zip": "portable"}

# --- Ed25519 ---

P = 2**255 - 19
ORDER = 2**252 + 27742317777372353535851937790883648493
D = -121665 * pow(121666, P - 2, P) % P
ROOT_OF_MINUS_1 = pow(2, (P - 1) // 4, P)

Point = tuple[int, int, int, int]  # x = X / Z, y = Y / Z, x * y = T / Z


def add(a: Point, b: Point) -> Point:
    e = (a[1] - a[0]) * (b[1] - b[0]) % P
    f = (a[1] + a[0]) * (b[1] + b[0]) % P
    g = 2 * a[3] * b[3] * D % P
    h = 2 * a[2] * b[2] % P
    i, j, k, m = f - e, h - g, h + g, f + e
    return i * j % P, k * m % P, j * k % P, i * m % P


def multiply(number: int, point: Point) -> Point:
    result = (0, 1, 1, 0)
    while number > 0:
        if number & 1:
            result = add(result, point)
        point = add(point, point)
        number >>= 1
    return result


def x_of(y: int, is_odd: int) -> int:
    square = (y * y - 1) * pow(D * y * y + 1, P - 2, P) % P
    x = pow(square, (P + 3) // 8, P)
    if (x * x - square) % P != 0:
        x = x * ROOT_OF_MINUS_1 % P
    return P - x if x & 1 != is_odd else x


BASE_Y = 4 * pow(5, P - 2, P) % P
BASE_X = x_of(BASE_Y, 0)
BASE = (BASE_X, BASE_Y, 1, BASE_X * BASE_Y % P)


def pack(point: Point) -> bytes:
    inverse = pow(point[2], P - 2, P)
    x, y = point[0] * inverse % P, point[1] * inverse % P
    return (y | (x & 1) << 255).to_bytes(32, "little")


def expand(seed: bytes) -> tuple[int, bytes]:
    digest = hashlib.sha512(seed).digest()
    number = int.from_bytes(digest[:32], "little")
    return number & (1 << 254) - 8 | 1 << 254, digest[32:]


def public_key(seed: bytes) -> bytes:
    return pack(multiply(expand(seed)[0], BASE))


def hash_number(*parts: bytes) -> int:
    return int.from_bytes(hashlib.sha512(b"".join(parts)).digest(), "little") % ORDER


def signature(seed: bytes, message: bytes) -> bytes:
    secret, prefix = expand(seed)
    r = hash_number(prefix, message)
    start = pack(multiply(r, BASE))
    s = (r + hash_number(start, public_key(seed), message) * secret) % ORDER
    return start + s.to_bytes(32, "little")


# --- The key file ---


def lock(seed: bytes, passphrase: str, salt: bytes) -> tuple[bytes, bytes]:
    """The seed hidden with the passphrase, or shown again, and a mark of the hidden one."""
    keys = hashlib.scrypt(passphrase.encode(), salt=salt, n=2**16, r=8, p=1, maxmem=2**27, dklen=64)
    return bytes(a ^ b for a, b in zip(seed, keys)), keys[32:]


def write_key(path: pathlib.Path, seed: bytes, passphrase: str) -> None:
    salt = secrets.token_bytes(32)
    hidden, check_key = lock(seed, passphrase, salt)
    check = hmac.digest(check_key, salt + hidden, "sha256")
    text = json.dumps({"format": FORMAT, "salt": salt.hex(), "seed": hidden.hex(),
                       "check": check.hex()})
    with path.open("x", encoding="ascii") as file:  # Never over another key.
        file.write(text + "\n")


def read_key(path: pathlib.Path, passphrase: str) -> bytes:
    data = json.loads(path.read_text(encoding="ascii"))
    salt, hidden = bytes.fromhex(data["salt"]), bytes.fromhex(data["seed"])
    seed, check_key = lock(hidden, passphrase, salt)
    if not hmac.compare_digest(hmac.digest(check_key, salt + hidden, "sha256").hex(), data["check"]):
        sys.exit("The passphrase is wrong, or the key file is damaged.")
    return seed


def show_public_key(seed: bytes) -> None:
    print("Public key, which may be shown to anyone:")
    print(public_key(seed).hex())


# --- update.json ---


def described(path: pathlib.Path) -> dict:
    match = PACKAGE.fullmatch(path.name)
    data = path.read_bytes()
    return {"system": match[2], "kind": KINDS[match[3]], "name": path.name, "size": len(data),
            "sha256": hashlib.sha256(data).hexdigest()}


def describe(folder: pathlib.Path, notes: pathlib.Path) -> None:
    packages = sorted(path for path in folder.iterdir() if PACKAGE.fullmatch(path.name))
    versions = {PACKAGE.fullmatch(path.name)[1] for path in packages}
    kinds = {path.suffix for path in packages}
    if len(versions) != 1 or kinds != {".exe", ".zip"}:
        sys.exit("The folder must have the installer and the .zip of one version.")
    info = {"format": FORMAT, "version": versions.pop(), "notes": notes.read_text(encoding="utf-8"),
            "packages": [described(path) for path in packages]}
    text = json.dumps(info, indent=2, ensure_ascii=False) + "\n"
    (folder / "update.json").write_bytes(text.encode())


def sign(folder: pathlib.Path, key: pathlib.Path) -> None:
    message = (folder / "update.json").read_bytes()
    info = json.loads(message)
    if not info["packages"]:
        sys.exit("update.json names no packages.")
    for package in info["packages"]:
        path = folder / package["name"]
        match = PACKAGE.fullmatch(package["name"])
        is_ours = match is not None and match[1] == info["version"] and path.is_file()
        if not is_ours or described(path) != package:
            sys.exit(f"{package['name']} is missing or not what update.json says. Nothing signed.")
        print(f"ok: {package['name']}")
    seed = read_key(key, getpass.getpass("Passphrase: "))
    (folder / "update.json.sig").write_bytes(signature(seed, message))
    print(f"Signed version {info['version']}. Add update.json.sig to the draft release.")


def new_key(path: pathlib.Path) -> None:
    if path.exists():
        sys.exit(f"{path} exists already.")
    passphrase = getpass.getpass("New passphrase, at least 12 characters: ")
    if len(passphrase) < 12:
        sys.exit("That is too short.")
    if getpass.getpass("Again: ") != passphrase:
        sys.exit("They are not the same.")
    seed = secrets.token_bytes(32)
    write_key(path, seed, passphrase)
    show_public_key(seed)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    commands = parser.add_subparsers(dest="command", required=True)
    for name, arguments in (("new-key", ["key"]), ("public-key", ["key"]),
                            ("describe", ["folder", "notes"]), ("sign", ["folder", "key"])):
        command = commands.add_parser(name)
        for argument in arguments:
            command.add_argument(argument, type=pathlib.Path)
    options = parser.parse_args()
    if options.command == "new-key":
        new_key(options.key)
    elif options.command == "public-key":
        show_public_key(read_key(options.key, getpass.getpass("Passphrase: ")))
    elif options.command == "describe":
        describe(options.folder, options.notes)
    else:
        sign(options.folder, options.key)


if __name__ == "__main__":
    main()
