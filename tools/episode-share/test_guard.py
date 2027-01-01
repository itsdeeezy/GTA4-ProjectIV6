"""Offline smoke and rejection tests for the IV6 episode-sharing preflight."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile


def run(game):
    csc = Path(os.environ['WINDIR']) / 'Microsoft.NET/Framework/v4.0.30319/csc.exe'
    source = Path(__file__).resolve().with_name('EpisodeGuard.cs')
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp)
        exe = folder / 'EpisodeGuard.exe'
        subprocess.run([csc, '/nologo', '/define:EPISODE_GUARD_EXE', '/out:' + str(exe), source], check=True)
        for extra in [[], ['--quick']]:
            subprocess.run([exe, game, *extra], check=True)

        # No stock data, archives or game executables are copied into this fixture.
        bad = folder / 'modified'
        files = [
            'common/data/vehicles.ide', 'TLAD/common/data/WeaponInfo.xml', 'TBoGT/pc/anim/anim.img',
            'update/TBoGT/common/data/carcols.dat','update/elsewhere/common/data/carcols.dat',
            'plugins/TACE.asi', 'update/The Actual Complete Edition/data.img',
            'update/TBoGT/common/data/WeaponInfo.xml', 'update/carpack/IV/common/data/default.ide',
            'update/common/data/iv6episodes/e0/items.ide', 'update/common/data/frontend_menus.xml',
            'update/IV6Garage/IV/iv6share.img', 'README-TACE.txt',
        ]
        for name in files:
            f = bad / name
            f.parent.mkdir(parents=True, exist_ok=True)
            f.write_bytes(b'X'*4331 if name.endswith('carcols.dat') else b'fixture')
        result = subprocess.run([exe, bad], capture_output=True, text=True)
        if result.returncode != 1:
            raise AssertionError('Expected rejection for conflicting installation')
        for reason in [
            'FusionFix was not found',
            r'Unverified table: common\data\vehicles.ide',
            r'Unverified table: TLAD\common\data\WeaponInfo.xml',
            r'Unverified archive: TBoGT\pc\anim\anim.img',
            r'Missing: common\data\animgrp.dat',
            r'Possible override: update\TBoGT\common\data\carcols.dat',
            r'Possible override: update\elsewhere\common\data\carcols.dat',
            r'Possible episode pack: plugins\TACE.asi',
            r'Possible episode pack: update\The Actual Complete Edition',
            r'Possible override: update\TBoGT\common\data\WeaponInfo.xml',
            r'Possible override: update\carpack\IV\common\data\default.ide',
            r'Existing overlay redirect: update\common\data\iv6episodes',
        ]:
            if reason not in result.stderr:
                raise AssertionError('Missing diagnostic ' + reason)
        for name in ('frontend_menus.xml', 'iv6share.img', 'README-TACE.txt'):
            if name in result.stderr:
                raise AssertionError('False positive ' + name)
        print('PASS missing and altered data, conflicting packs, redirects, and unrelated IV6 files')


if __name__ == '__main__':
    if len(sys.argv) != 2:
        raise SystemExit('Usage: test_guard.py <verified clean GTAIV folder with FusionFix>')
    run(Path(sys.argv[1]))
