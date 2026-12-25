import importlib.util
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest.mock import patch

MODULE = Path(__file__).resolve().parents[1] / 'tools' / 'one_click.py'
spec = importlib.util.spec_from_file_location('one_click', MODULE)
one_click = importlib.util.module_from_spec(spec)
spec.loader.exec_module(one_click)


class OneClickTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.base = Path(self.temp.name)
        self.engine = self.base / 'engine source'
        (self.engine / 'Code').mkdir(parents=True)
        (self.engine / 'cmake_files.cmake').touch()
        (self.engine / '.git').mkdir()
        self.game = self.base / 'PC game'
        (self.game / 'Game' / 'Data' / 'pre').mkdir(parents=True)
        self.root = self.base / 'project'
        self.root.mkdir()
        for name in one_click.KIT_FILES:
            (self.root / name).write_text('test')
        for name in one_click.KIT_DIRS:
            (self.root / name).mkdir()
            (self.root / name / 'input.txt').write_text('test')

    def test_selects_installed_game_data_and_rejects_other_input(self):
        self.assertEqual(one_click.data_path(self.game), (self.game / 'Game' / 'Data').resolve())
        with self.assertRaises(ValueError):
            one_click.engine_path(self.game)
        with self.assertRaises(ValueError):
            one_click.mount('/tmp/with,comma', '/engine', True)

    def test_staged_kit_excludes_private_data_and_outputs(self):
        (self.root / 'private').mkdir()
        (self.root / 'private' / 'source.txt').write_text('private')
        (self.root / 'out').mkdir()
        stage = self.base / 'stage'
        stage.mkdir()
        with patch.object(one_click, 'ROOT', self.root):
            one_click.stage_kit(stage)
        self.assertTrue((stage / 'engine' / 'input.txt').is_file())
        self.assertFalse((stage / 'private').exists())
        self.assertFalse((stage / 'out').exists())

    def test_native_folder_selection_handles_spaces_and_cancellation(self):
        result = subprocess.CompletedProcess(['dialog'], 0, stdout='/tmp/My Game\n', stderr='')
        with patch.object(one_click.sys, 'platform', 'darwin'), \
             patch.object(one_click.subprocess, 'run', return_value=result):
            self.assertEqual(one_click.choose_folder('Choose game'), Path('/tmp/My Game'))
        cancelled = subprocess.CompletedProcess(['dialog'], 1, stdout='', stderr='cancelled')
        with patch.object(one_click.sys, 'platform', 'win32'), \
             patch.object(one_click.subprocess, 'run', return_value=cancelled):
            with self.assertRaises(RuntimeError):
                one_click.choose_folder('Choose game')

    def run_build(self, fail_build=False, mini_cia=True):
        calls = []

        def fake_run(args, **kwargs):
            calls.append([str(value) for value in args])
            if fail_build and 'build.py arm' in ' '.join(map(str, args)):
                raise subprocess.CalledProcessError(1, args)
            return subprocess.CompletedProcess(args, 0)

        with patch.object(one_click, 'ROOT', self.root), \
             patch.object(one_click.shutil, 'which', return_value='/usr/bin/docker'), \
             patch.object(one_click.subprocess, 'run', side_effect=fake_run):
            if fail_build:
                with self.assertRaises(subprocess.CalledProcessError):
                    one_click.build(self.engine, self.game)
            else:
                result = one_click.build(self.engine, self.game, mini_cia=mini_cia)
                self.assertTrue(result.is_dir())
        return calls

    def test_inputs_are_read_only_and_result_uses_unique_folder(self):
        calls = self.run_build()
        rendered = [' '.join(call) for call in calls]
        self.assertTrue(any('mini_cia.py fetch' in call and '/retail' not in call for call in rendered))
        self.assertTrue(any('--network=none' in call and 'mini_cia.py pack' in call for call in rendered))
        self.assertTrue(any('target=/engine,readonly' in call for call in rendered))
        self.assertTrue(any('target=/retail,readonly' in call for call in rendered))
        self.assertTrue(any('--network=none' in call and 'make_sd.py' in call for call in rendered))
        self.assertTrue(any('docker volume rm thug-3ds-' in call for call in rendered))
        self.assertTrue(any('source=thug-3ds-compiler-cache-v1,target=/cache' in call for call in rendered))
        self.assertFalse(any(call[:3] == ['docker', 'volume', 'rm'] and
                             call[-1] == one_click.CACHE for call in calls))
        self.assertEqual(len(list((self.root / 'out').iterdir())), 1)

    def test_3dsx_only(self):
        calls = self.run_build(mini_cia=False)
        self.assertFalse(any('mini_cia.py' in ' '.join(call) for call in calls))
        self.assertTrue(any('make_sd.py' in ' '.join(call) for call in calls))

    def test_build_failure_removes_owned_volume_without_creating_output(self):
        calls = self.run_build(fail_build=True)
        self.assertTrue(any(call[:3] == ['docker', 'volume', 'rm'] for call in calls))
        self.assertFalse((self.root / 'out').exists())


if __name__ == '__main__':
    unittest.main()
