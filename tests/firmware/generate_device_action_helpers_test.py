#!/usr/bin/env python3
"""Extract complete production device send helpers for host transport tests."""
import argparse
from pathlib import Path
import re
from generate_climate_update_test import definition

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--output', required=True, type=Path)
args = parser.parse_args()
root = Path(__file__).resolve().parents[2]
source = (root / 'components/espcontrol/button_grid_actions.h').read_text()
# Only the cover command has multiple overloads. Extract the ParsedCfg version.
cover_source = source.split('\ninline void send_cover_command_action(const std::string', 1)[0]
text = Path(__file__).with_name('device_action_helpers_test.cpp.in').read_text()
for name in re.findall(r'// @production-function (\w+)', text):
    header = cover_source if name == 'send_cover_command_action' else source
    text = text.replace('// @production-function ' + name, definition(header, name))
args.output.write_text('// Generated from production device action helpers.\n' + text)
