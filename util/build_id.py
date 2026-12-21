import os
import random


def main():
    # Reproduce a tested build without changing the default EEPROM invalidation policy.
    value = os.environ.get("VIAL_BUILD_ID")
    build_id = random.randrange(0, 2 ** 24 - 1) if value is None else int(value, 16)
    if not 0 <= build_id < 0xFFFFFF:
        raise ValueError("VIAL_BUILD_ID must be between 000000 and FFFFFE")
    print("#define BUILD_ID ((uint32_t)0x{:08X})".format(build_id))


if __name__ == "__main__":
    main()
