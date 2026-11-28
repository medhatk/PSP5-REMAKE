## Improvements in PSP5 REMAKE __VERSION__

- Fixed detection of older ARK-4 versions that report the major version in a packed value. PSP5 REMAKE now selects ARK-4 settings handling correctly.
- ARK-4 now ignores ARK-5-only setting forms (`cpuclock:N`, `highmem:*`, and `mscache:*`) when loading `SETTINGS.TXT`, preventing unsupported values from being applied or written back as ARK-4 settings.
