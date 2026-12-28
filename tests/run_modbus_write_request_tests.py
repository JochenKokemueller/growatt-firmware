#!/usr/bin/env python3
"""Exercise actual request validation/dispatch with the real Modbus library."""
from run_modbus_write_tests import run

if __name__ == '__main__':
    for enabled in (0, 1):
        for test in ('test_modbus_write_request.cpp', 'test_modbus_write_body.cpp'):
            result = run(enabled, test)
            if result:
                raise SystemExit(result)
