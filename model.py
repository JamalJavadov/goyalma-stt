"""Convert the pinned Azerbaijani checkpoint to whisper.cpp FP16 without pickle."""
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import numpy as np


def fetch(name, url, expected, *options):
    path = Path('build') / name
    if not path.exists():
        subprocess.run(['curl', '-fsSL', '--retry', '3', *options, url, '-o', path], check=True)
    with path.open('rb') as stream:
        digest = hashlib.file_digest(stream, 'sha256').hexdigest()
    if digest != expected:
        raise ValueError(f'Invalid digest for {name}')
    return path


def convert_name(key):
    key = key.removeprefix('model.')
    for src, dst in [
        ('layers.', 'blocks.'), ('self_attn', 'attn'), ('encoder_attn', 'cross_attn'),
        ('attn_layer_norm', 'attn_ln'), ('final_layer_norm', 'mlp_ln'),
        ('k_proj', 'key'), ('v_proj', 'value'), ('q_proj', 'query'), ('out_proj', 'out'),
        ('fc1', 'mlp.0'), ('fc2', 'mlp.2'), ('encoder.layer_norm', 'encoder.ln_post'),
        ('decoder.layer_norm', 'decoder.ln'), ('embed_positions.weight', 'positional_embedding'),
        ('embed_tokens', 'token_embedding')
    ]:
        key = key.replace(src, dst)
    return key.encode()


def convert():
    Path('build').mkdir(exist_ok=True)
    header = fetch('header', 'https://huggingface.co/ggerganov/whisper.cpp/resolve/main/ggml-large-v3-turbo.bin',
                   '89a17613bcf1ac3ae7586a1d70e2d1f409bb70028fee307c2410be68f06b681e', '-r', '0-999999')
    weights = fetch('model.safetensors', 'https://huggingface.co/hasan0v/whisper-turbo-az/resolve/'
                    'ff34fa80c069e17955518eaff8f5746a4dc5667b/model.safetensors',
                    '2f2aec1c1b77117e7a40c07abafed9a26b8d28ce0e29aca716757c9fb2f2dde6')
    with weights.open('rb') as stream:
        entries = json.loads(stream.read(int.from_bytes(stream.read(8), 'little')))
        start = stream.tell()
    out = Path('build/model.tmp')
    with out.open('wb') as f:
        # Shared Turbo architecture, mel filters and vocabulary, ending before the first tensor.
        f.write(header.read_bytes()[:611057])
        for key, item in entries.items():
            if key in ('__metadata__', 'proj_out.weight'):
                continue
            name = convert_name(key)
            if item['dtype'] != 'F32':
                raise ValueError(key)
            x = np.memmap(weights, '<f4', 'r', offset=start + item['data_offsets'][0], shape=tuple(item['shape']))
            fp16 = int(x.ndim > 1 and not name.endswith(b'positional_embedding'))
            if name in (b'encoder.conv1.bias', b'encoder.conv2.bias'):
                x = x.reshape(-1, 1)
            f.write(struct.pack('<iii', x.ndim, len(name), fp16))
            f.write(struct.pack('<' + 'i'*x.ndim, *reversed(x.shape)))
            f.write(name)
            x.astype('<f2' if fp16 else '<f4', copy=False).tofile(f)
    out.replace('build/model.bin')


if __name__ == '__main__':
    convert()
