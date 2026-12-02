# Parche: torchaudio nuevo exige torchcodec; usamos soundfile para leer/guardar WAV.
try:
    import torch
    import torchaudio
    import soundfile as _sf

    def _save(uri, src, sample_rate, *args, **kwargs):
        d = src.detach().cpu().numpy()
        if d.ndim == 2:
            d = d.T
        _sf.write(str(uri), d, int(sample_rate))

    def _load(uri, *args, **kwargs):
        d, sr = _sf.read(str(uri), always_2d=True, dtype="float32")
        return torch.from_numpy(d.T.copy()), sr

    torchaudio.save = _save
    torchaudio.load = _load
except Exception:
    pass
