"""Where the title update's recompiled code is: FM2_PPC_DIR if set, else out/ppc_tu4_rexenon (what the TU build
compiles since the ReXenon switch), else out/ppc_tu4 (older XenonRecomp output)."""
import os

ROOT = os.environ.get('LIFT_ROOT') or os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))


def ppc_tu4(root=ROOT):
    if os.environ.get('FM2_PPC_DIR'):
        return os.environ['FM2_PPC_DIR']
    for name in ('ppc_tu4_rexenon', 'ppc_tu4'):
        p = os.path.join(root, 'out', name)
        if os.path.exists(os.path.join(p, 'ppc_func_mapping.cpp')):
            return p
    return os.path.join(root, 'out', 'ppc_tu4_rexenon')
