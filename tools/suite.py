"""Generate the extended Premake workspace and run its registered Linux tests."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[1]
DATA = ROOT / 'tools/premake'


def projects():
    return json.loads((DATA / 'targets.json').read_text())['projects']


def cases():
    return json.loads((DATA / 'cases.json').read_text())


def configure(build, settings):
    build.mkdir(parents=True, exist_ok=True)
    config = {key: os.environ.get(key, default) for key, default in (
        ('OR2_ENHANCEMENTS', 'ON'), ('OR2_X87_FAST', 'OFF'),
        ('OR2_EXE', ''), ('OR2_PC_ASSET_ROOT', ''))}
    config.update(settings)
    for key in ('OR2_EXE', 'OR2_PC_ASSET_ROOT'):
        if config[key]:
            config[key] = str(Path(config[key]).resolve())
    subprocess.run(['premake5', '--suite', 'gmake2'], cwd=ROOT, check=True,
                   env={**os.environ, **config, 'OR2_TEST_BUILD': str(build)})
    (build / 'settings.json').write_text(json.dumps(config, indent=2))


def run(build, names, output):
    config = json.loads((build / 'settings.json').read_text())
    env = {**os.environ, **config}
    values = dict(root=ROOT, build=build, python=sys.executable, cxx=env.get('CXX', 'c++'),
                  assets=config['OR2_PC_ASSET_ROOT'], exe=config['OR2_EXE'])
    registry = cases()
    targets = projects()
    report = ET.Element('testsuite', name='OR2')
    failures = 0
    for name in names or registry:
        spec = registry[name]
        case = ET.SubElement(report, 'testcase', name=name)
        if ('{assets}' in str(spec) and not values['assets']) or ('{exe}' in str(spec) and not values['exe']):
            ET.SubElement(case, 'skipped', message='Missing game files')
            continue
        cmd = [arg.format_map(values) for arg in spec['command']]
        if cmd[0] in targets:
            cmd[0] = str(build / cmd[0])
        extra = dict(item.split('=', 1) for item in spec.get('environment', '').split(';') if item)
        print(name, flush=True)
        try:
            result = subprocess.run(cmd, cwd=build, env={**env, **extra}, timeout=int(spec.get('timeout', 300)))
            if str(result.returncode) == spec.get('skip_return_code'):
                ET.SubElement(case, 'skipped')
            elif result.returncode:
                result.check_returncode()
        except (OSError, subprocess.SubprocessError) as exc:
            ET.SubElement(case, 'failure', message=str(exc))
            print(exc, file=sys.stderr)
            failures += 1
    report.set('tests', str(len(report)))
    report.set('failures', str(failures))
    report.set('skipped', str(len(report.findall('testcase/skipped'))))
    ET.ElementTree(report).write(output or build / 'results.xml', encoding='utf-8')
    print(report.attrib)
    return int(bool(failures))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action', choices=['configure', 'run'])
    parser.add_argument('build', type=Path)
    parser.add_argument('names', nargs='*')
    parser.add_argument('--xml', type=Path)
    parser.add_argument('-D', dest='settings', action='append', default=[])
    args = parser.parse_args()
    folder = args.build.resolve()
    if args.action == 'configure':
        configure(folder, dict(item.split('=', 1) for item in args.settings))
    else:
        sys.exit(run(folder, args.names, args.xml))
