"""Disposable runner: make minimal synthetic protobufs, never read user data.

No protoc or pip install required. Retention is byte-for-byte, not a claim
about default filling or how the running IME deserializes a profile.
"""
import argparse
import base64
import json


def varint(value: int) -> bytes:
    if value < 0:
        raise ValueError('non-negative integers only')
    output = bytearray()
    while value > 127:
        output.append(128 | value & 127)
        value >>= 7
    output.append(value)
    return bytes(output)


def field(tag: int, value) -> bytes:
    if isinstance(value, int):
        return varint(tag << 3) + varint(value)
    data = value.encode('utf-8') if isinstance(value, str) else value
    return varint((tag << 3) | 2) + varint(len(data)) + data


def profile(rekey: bool, *, spelling_off: bool = False) -> dict[str, bytes]:
    if spelling_off and not rekey:
        raise ValueError('only the Rekey upgrade fixture can request spelling off')
    # Config: session_keymap, live, theme, local Zenz enablement and delay.
    config = (field(41, 1 if rekey else 2) + field(69, 1) + field(136, 1)
              + field(1003, 1) + field(1004, 680))
    # Preserve a forward-compatible repeated RekeyPhrase unknown to old Mozc.
    if rekey:
        config += field(11001, field(1, 'かくにん') + field(2, '確認用定型文'))
        # Retain opt-in maximum across updates without enabling it by default.
        config += field(11002, 4)
        if spelling_off:
            # Explicitly preserve an existing independent false setting. The
            # settings warning in 0.5.3 should not turn this back on.
            config += field(88, 0)
    # UserDictionaryStorage -> UserDictionary -> Entry.
    label = 'Rekey' if rekey else 'Mozkey'
    entry = field(1, 'どうさしけん') + field(2, label + '動作試験') + field(5, 1)
    dictionary = field(1, 7) + field(3, label + '試験') + field(4, entry)
    return {'config1.db': config, 'user_dictionary.db': field(2, dictionary)}


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--rekey-spelling-off', action='store_true')
    args = parser.parse_args()
    print(json.dumps({
        key: {name: base64.b64encode(data).decode('ascii')
              for name, data in profile(
                  key == 'Rekey', spelling_off=args.rekey_spelling_off and key == 'Rekey').items()}
        for key in ('Rekey', 'Mozkey')
    }))
