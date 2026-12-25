"""Prepare private SDK copies and shader tables for the Premake Vulkan build."""
import json
import os
from pathlib import Path
import re
from string import Template
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
DEPS = ROOT / 'work/deps/fsr'
SDK = Path(os.getenv('OR2_FSR_SDK_ROOT', DEPS / '3.1'))
RULES = json.loads((ROOT / 'tools/premake/fsr.json').read_text())


def patched(source, group, **variables):
    text = (SDK / 'sdk' / source).read_text()
    for before, after in RULES[group]:
        text = text.replace(Template(before).substitute(variables), Template(after).substitute(variables))
    return text


def generate(out):
    host = Path('include/FidelityFX/host')
    (out / host / 'backends/vk').mkdir(parents=True, exist_ok=True)
    for name, group in [('ffx_fsr3upscaler.h', 'context_header'), ('backends/vk/ffx_vk.h', 'vk_header')]:
        (out / host / name).write_text(patched(host / name, group))

    backend = patched('src/backends/vk/ffx_vk.cpp', 'backend_source')
    for entry in ('EnumerateDeviceExtensionProperties', 'GetPhysicalDeviceFeatures', 'GetPhysicalDeviceFeatures2',
                  'GetPhysicalDeviceProperties', 'GetPhysicalDeviceProperties2', 'GetPhysicalDeviceMemoryProperties',
                  'CreateBuffer', 'CmdFillBuffer'):
        backend = re.sub(r'([^a-zA-Z0-9_.])vk' + entry + r'\(', r'\1or2_ffx_vk::vk' + entry + '(', backend)
    for field in ('pGpuJobs', 'pResourceViews', 'pStagingRingBuffer', 'pPipelineLayouts',
                  'pResources', 'pEffectContexts', 'extensionProperties'):
        pattern = rf'backendContext->{field} = [^;]+;'
        align = 'pMem = reinterpret_cast<uint8_t*>((reinterpret_cast<uintptr_t>(pMem) + 63) & ~uintptr_t(63));'
        backend, count = re.subn(pattern, lambda m: align + '\n        ' + m[0], backend)
        if not count:
            raise ValueError(f'Pinned SDK scratch mapping changed for {field}')
    names = '#include "ffx_names.hpp"\n'
    (out / 'ffx_vk_upscaling.cpp').write_text(names + '#include "ffx_vk_dispatch.hpp"\n' + backend)
    component = patched('src/components/fsr3upscaler/ffx_fsr3upscaler.cpp', 'component_source')
    (out / 'ffx_fsr3upscaler.cpp').write_text(names + '#include <cstdio>\n' + component)

    def shaders(version, filename, *args):
        subprocess.run([sys.executable, ROOT / f'tools/compile_fsr{version}_shaders.py',
                        '--output', out / filename, '--validator', 'spirv-val', *args], check=True)

    shaders('31', 'fsr31_blobs.cpp', '--sdk', SDK, '--compiler', 'glslangValidator')
    if os.getenv('OR2_PS5_FSR4') == 'ON':
        shaders('4', 'fsr4_blobs.cpp', '--sources', DEPS / '4', '--sdk31', SDK,
                '--dxc', DEPS / 'dxc/bin/dxc', '--disassembler', 'spirv-dis')
    if os.getenv('OR2_FSR_FRAMEGEN') != 'ON':
        return
    shaders('_fg', 'frame_generation_blobs.cpp', '--sdk', SDK, '--compiler', 'glslangValidator')
    for effect, context, anchor in [
        ('frameinterpolation', 'FfxFrameInterpolationContext_Private', '    // call out for device caps.'),
        ('opticalflow', 'FfxOpticalflowContext_Private',
         '    errorCode = context->contextDescription.backendInterface.fpGetDeviceCapabilities')]:
        source = patched(f'src/components/{effect}/ffx_{effect}.cpp', 'fg_component',
                         effect=effect, fg_private=context, fg_guard_anchor=anchor)
        (out / f'ffx_{effect}.cpp').write_text(names + source)
        header = host / f'ffx_{effect}.h'
        original = (SDK / 'sdk' / header).read_text()
        (out / header).write_text(re.sub(r'(#define FFX_[A-Z]+_CONTEXT_SIZE) ([^\n]+)',
                                         r'\1 (\2 * (sizeof(wchar_t) > 2 ? 2 : 1))', original))


if __name__ == '__main__':
    generate(Path(sys.argv[1]))
