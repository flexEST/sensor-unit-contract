import pathlib
import subprocess
import tempfile
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]
EX = ROOT / 'examples'


class CliTests(unittest.TestCase):
    def execute(self, units, sensors, readings):
        return subprocess.run(
            [str(ROOT / 'sensor-unit-contract'), str(units), str(sensors), str(readings)],
            capture_output=True, text=True,
        )

    def run_text(self, readings, units=None, sensors=None):
        with tempfile.TemporaryDirectory() as tmp:
            p = pathlib.Path(tmp)
            (p / 'r').write_text(readings)
            (p / 'u').write_text(units if units is not None else (EX / 'units.tsv').read_text())
            (p / 's').write_text(sensors if sensors is not None else (EX / 'sensors.tsv').read_text())
            return self.execute(p / 'u', p / 's', p / 'r')

    def test_demo(self):
        r = self.execute(EX / 'units.tsv', EX / 'sensors.tsv', EX / 'readings.tsv')
        self.assertEqual(r.returncode, 1)
        self.assertEqual(r.stdout.splitlines()[1:], [
            'OUT_OF_RANGE\t4\tcold-room\t7 C outside [0, 5]',
            'DIMENSION_MISMATCH\t6\ttank-depth\tkPa (pressure) cannot convert to m (length)',
            'UNKNOWN_UNIT\t7\ttank-depth\tin',
            'UNKNOWN_SENSOR\t8\tspare-probe\tC',
            'MIXED_UNITS\t-\tcold-room\tC, K',
            'summary\t-\t-\trows=7 accepted=3 findings=5',
        ])

    def test_scaled_and_offset_inclusive_boundaries(self):
        r = self.run_text('sensor\tunit\tvalue\ncold-room\tK\t273.15\ncold-room\tK\t278.15\ntank-depth\tcm\t50\ntank-depth\tcm\t200\n')
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertIn('rows=4 accepted=4 findings=0', r.stdout)

    def test_reverse_offset_and_non_base_canonical(self):
        r = self.run_text('sensor\tunit\tvalue\npipe\tm\t1.2\nfreezer\tC\t0\n',
                          sensors='sensor\tcanonical_unit\tmin\tmax\npipe\tcm\t120\t120\nfreezer\tK\t273.15\t273.15\n')
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)

    def test_mixed_units_detected_even_in_range(self):
        r = self.run_text('sensor\tunit\tvalue\ncold-room\tK\t276.15\ncold-room\tC\t2\n')
        self.assertEqual(r.returncode, 1)
        self.assertIn('MIXED_UNITS\t-\tcold-room\tC, K', r.stdout)
        self.assertIn('rows=2 accepted=2 findings=1', r.stdout)

    def test_invalid_values_do_not_pollute_unit_mix(self):
        r = self.run_text('sensor\tunit\tvalue\ntank-depth\tm\t1\n\ntank-depth\tcm\tnan\ntank-depth\tcm\t2.0extra\n')
        self.assertEqual(r.returncode, 1)
        self.assertIn('INVALID_VALUE\t4\ttank-depth', r.stdout)
        self.assertIn('INVALID_VALUE\t5\ttank-depth', r.stdout)
        self.assertNotIn('MIXED_UNITS', r.stdout)

    def test_bad_contracts(self):
        for name, units, sensors in [
            ('zero scale', 'unit\tdimension\tscale\toffset\nm\tlength\t0\t0\n', None),
            ('duplicate unit', (EX / 'units.tsv').read_text() + 'm\tlength\t1\t0\n', None),
            ('unknown canonical unit', None, 'sensor\tcanonical_unit\tmin\tmax\ns\tin\t0\t10\n'),
            ('reversed interval', None, 'sensor\tcanonical_unit\tmin\tmax\ns\tm\t10\t0\n'),
        ]:
            with self.subTest(name=name):
                r = self.run_text('sensor\tunit\tvalue\n', units, sensors)
                self.assertEqual(r.returncode, 2)
                self.assertFalse(r.stdout)

    def test_structural_error_discards_partial_report(self):
        r = self.run_text('sensor\tunit\tvalue\nspare\tcm\t2\ntank-depth\tcm\n')
        self.assertEqual(r.returncode, 2)
        self.assertFalse(r.stdout)
        self.assertIn(':3: missing or extra field', r.stderr)


if __name__ == '__main__':
    unittest.main()
