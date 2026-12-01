"""Checks that do not require or publish game ROM data."""
import importlib.util
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
import zipfile

ROOT = Path(__file__).resolve().parents[1]


class BuilderTests(unittest.TestCase):
    def test_instruction_manifest_is_addresses_only(self):
        data = json.loads((ROOT / 'reference/logic/instruction_starts.json').read_text())
        keys = data['instruction_keys']
        self.assertEqual(len(keys), 19285)
        self.assertEqual(len({tuple(k) for k in keys}), 19285)
        self.assertEqual(set(data), {'program_sha256', 'instruction_keys'})
        self.assertTrue(all(0 <= pc < 0xc000 and bank == 0 or 0xf000 <= pc < 0xf800 and 0 <= bank < 32 for pc, bank in keys))

    def test_help_requires_no_rom_or_sdk(self):
        result = subprocess.run([sys.executable, str(ROOT / 'build.py'), '--help'], capture_output=True, text=True)
        self.assertEqual(result.returncode, 0)
        self.assertIn('--prepare-only', result.stdout)

    def test_unknown_rom_is_rejected(self):
        with tempfile.TemporaryDirectory() as td:
            folder = Path(td)
            archive = folder / 'wrong.zip'
            with zipfile.ZipFile(archive, 'w') as z:
                z.writestr('cpu.bin', b'not the original ROM')
            spec = folder / 'spec.xml'
            spec.write_text('<mame><machine name="rygar"><rom name="cpu.bin" size="1" crc="00000000" sha1="0" region="maincpu" offset="0"/></machine></mame>')
            out = folder / 'extracted'
            result = subprocess.run([sys.executable, str(ROOT / 'tools/extract_roms.py'), str(archive), '--xml', str(spec), '--out', str(out)], capture_output=True, text=True)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn('ROM validation failed', result.stderr)
            self.assertFalse(out.exists())

    def test_public_export_excludes_private_outputs(self):
        spec = importlib.util.spec_from_file_location('export_source', ROOT / 'tools/export_source.py')
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        files = [p.relative_to(ROOT) for p in module.public_files()]
        for p in files:
            self.assertNotIn(p.suffix, {'.zip', '.bin', '.iso', '.wav', '.mca'})
            self.assertNotIn(p.parts[0], {'extracted', 'output'})
            self.assertNotIn('generated', p.parts)
            self.assertNotIn(p.name, {'effects_table.h', 'music_tracks.h', 'pause_art.h'})
        self.assertIn(Path('build.py'), files)
        self.assertIn(Path('saturn/console.c'), files)

    def test_audio_plan_covers_all_tracks_and_effects(self):
        plan = json.loads((ROOT / 'reference/audio_recipe.json').read_text())
        music = {int(c, 16) for batch in plan if batch['folder'] != 'effects' for c in batch['commands']}
        self.assertEqual(music, set(range(0x30, 0x40)))
        effects = next(p for p in plan if p['folder'] == 'effects')
        self.assertEqual(len(effects['commands']), 42)
        self.assertEqual(effects['seconds'], 12)


if __name__ == '__main__':
    unittest.main()
