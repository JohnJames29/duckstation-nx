# Switch policy tests

From the complete distribution root, run `bash tools/test-switch-policy.sh`.

This compiles a host executable against production `switch_input_policy.h`, `switch_shortcuts.h`, the HOME loader's `launch_config.h`, and DuckStation's SimpleINI header. It checks sideways physical orientation, all simultaneous combinations of ten available single-Joy-Con controls, cardinal/diagonal stick rotation, menu timing, release barriers, native/logical player IDs, PS1 multitap order/caps, regional preset selection, mapping precedence, restart serialization, explicit unbound preferences, Unicode/playlist paths and malformed/truncated HOME launch records.

These are logic/serialization tests. They do not emulate libnx services, the PS1, HOME title installation, controller hardware or a display. The separate `tools/verify-candidate.py` validates generated binary formats and embedded resources. See `docs/HARDWARE-TEST.md` in the complete distribution for the remaining acceptance round.
