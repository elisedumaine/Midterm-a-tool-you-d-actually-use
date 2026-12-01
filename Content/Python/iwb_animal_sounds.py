"""The voices of the forest animals, synthesised in code (no recording needed).

Each sound is made sample by sample (oscillators, noise, envelopes), written to a
WAV in Intermediate/WorldBuilderAnimals and imported as /Game/WorldBuilder/Audio/
SW_IWB_Animal_<Name>.  AForestAnimal plays them (ForestAnimal.cpp, Voice):

    Squeak  bunny and beaver       Yip    fox
    Bleat   deer                   Grunt  boar
    Growl   a hungry animal        Munch  eating
    Happy   a pat, a joyful jump

Run in the editor:  import iwb_animal_sounds; iwb_animal_sounds.make_all()
(make_all(force=True) remakes them after changing a recipe).
"""
import math
import os
import random

import unreal

import iwb_river as river

DESTINATION = "/Game/WorldBuilder/Audio"
RATE = river.SOUND_RATE


def _envelope(t, length, attack, release):
    """Rises in `attack` seconds, falls over the last `release` seconds."""
    rise = min(1.0, t / attack) if attack > 0 else 1.0
    fall = min(1.0, (length - t) / release) if release > 0 else 1.0
    return max(0.0, rise * fall)


def _voice(phase, harmonics):
    """A voiced tone: a few harmonics, softer and softer (a throat, not a whistle)."""
    return sum(math.sin(phase * (n + 1)) / (n + 1) ** 1.3 for n in range(harmonics))


def _squeak(seed=1):
    """A short high squeak that slides up, with a little warble."""
    rng = random.Random(seed)
    length = 0.24
    out, phase = [], 0.0
    for i in range(int(length * RATE)):
        t = i / RATE
        freq = 1700.0 + 1100.0 * (t / length) + 90.0 * math.sin(t * 2 * math.pi * 28.0)
        phase += 2 * math.pi * freq / RATE
        out.append((_voice(phase, 3) + 0.05 * rng.uniform(-1, 1)) * _envelope(t, length, 0.015, 0.09) * 0.55)
    return out


def _yip(seed=2):
    """Two quick barks of a fox, a little hoarse."""
    rng = random.Random(seed)
    out = []
    for start, pitch in ((0.0, 1.0), (0.2, 1.12)):
        length, phase, rasp = 0.13, 0.0, 0.0
        while len(out) < int(start * RATE):
            out.append(0.0)
        for i in range(int(length * RATE)):
            t = i / RATE
            # Up then down, like "yap".
            freq = pitch * (800.0 + 700.0 * math.sin(math.pi * t / length))
            phase += 2 * math.pi * freq / RATE
            rasp = 0.7 * rasp + 0.3 * rng.uniform(-1, 1)
            out.append((_voice(phase, 5) * 0.8 + rasp * 0.35) * _envelope(t, length, 0.01, 0.06) * 0.6)
    return out


def _bleat(seed=3):
    """A deer's soft bleat: a nasal tone with a shaky vibrato."""
    rng = random.Random(seed)
    length = 0.62
    out, phase, breath = [], 0.0, 0.0
    for i in range(int(length * RATE)):
        t = i / RATE
        freq = 420.0 - 60.0 * (t / length) + 28.0 * math.sin(t * 2 * math.pi * 7.5)
        phase += 2 * math.pi * freq / RATE
        breath = 0.9 * breath + 0.1 * rng.uniform(-1, 1)
        out.append((_voice(phase, 7) * 0.6 + breath * 0.5) * _envelope(t, length, 0.04, 0.25) * 0.6)
    return out


def _grunt(seed=4):
    """Two low grunts of a boar: a rough pulse through the nose."""
    rng = random.Random(seed)
    out = []
    for start, length in ((0.0, 0.2), (0.27, 0.26)):
        while len(out) < int(start * RATE):
            out.append(0.0)
        phase, noise = 0.0, 0.0
        for i in range(int(length * RATE)):
            t = i / RATE
            freq = 105.0 + 25.0 * math.sin(math.pi * t / length)
            phase += 2 * math.pi * freq / RATE
            # A buzzing pulse (a narrow wave) and a snort of noise.
            pulse = math.sin(phase) ** 15 if math.sin(phase) > 0 else 0.0
            noise = 0.8 * noise + 0.2 * rng.uniform(-1, 1)
            out.append((pulse * 1.2 + _voice(phase, 4) * 0.4 + noise * 0.5) * _envelope(t, length, 0.02, 0.08) * 0.55)
    return out


def _growl(seed=5):
    """A low rumbling growl that swells and fades, rough like a throat."""
    rng = random.Random(seed)
    length = 1.3
    out, phase, low = [], 0.0, 0.0
    for i in range(int(length * RATE)):
        t = i / RATE
        freq = 85.0 + 15.0 * math.sin(t * 2 * math.pi * 1.3)
        phase += 2 * math.pi * freq / RATE
        low = 0.96 * low + 0.04 * rng.uniform(-1, 1)
        # Roughness: the sound flutters 28 times a second.
        flutter = 0.6 + 0.4 * math.sin(t * 2 * math.pi * 28.0)
        out.append((_voice(phase, 9) * 0.55 + low * 3.0) * flutter * _envelope(t, length, 0.2, 0.4) * 0.7)
    return out


def _munch(seed=6):
    """Four crunchy bites."""
    rng = random.Random(seed)
    length = 0.9
    bites = [0.0, 0.22, 0.43, 0.66]
    out, band, low = [], 0.0, 0.0
    for i in range(int(length * RATE)):
        t = i / RATE
        white = rng.uniform(-1, 1)
        # A band of noise (not too hissy, not too dull): the crunch.
        low = 0.7 * low + 0.3 * white
        band = low - (0.95 * band + 0.05 * low)
        level = sum(math.exp(-(t - at) * 30.0) for at in bites if t >= at)
        out.append(band * level * 0.9)
    return out


def _happy(seed=7):
    """Two little rising notes."""
    out = []
    for freq_from, freq_to in ((850.0, 1150.0), (1200.0, 1700.0)):
        length, phase = 0.14, 0.0
        for i in range(int(length * RATE)):
            t = i / RATE
            freq = freq_from + (freq_to - freq_from) * t / length
            phase += 2 * math.pi * freq / RATE
            out.append(_voice(phase, 2) * _envelope(t, length, 0.01, 0.05) * 0.5)
        out.extend([0.0] * int(0.04 * RATE))
    return out


SOUNDS = {
    "Squeak": _squeak,
    "Yip": _yip,
    "Bleat": _bleat,
    "Grunt": _grunt,
    "Growl": _growl,
    "Munch": _munch,
    "Happy": _happy,
}


def make(name, force=False):
    """Synthesises one sound and imports it (unless it already exists)."""
    asset_name = "SW_IWB_Animal_" + name
    path = "{}/{}".format(DESTINATION, asset_name)
    if not force and unreal.EditorAssetLibrary.does_asset_exist(path):
        return unreal.load_asset(path)
    folder = os.path.join(unreal.Paths.project_intermediate_dir(), "WorldBuilderAnimals")
    os.makedirs(folder, exist_ok=True)
    wav = os.path.join(folder, asset_name + ".wav")
    river._write_wav(wav, SOUNDS[name]())
    task = unreal.AssetImportTask()
    for key, value in (("filename", wav), ("destination_path", DESTINATION), ("destination_name", asset_name),
                       ("automated", True), ("replace_existing", True), ("save", True)):
        task.set_editor_property(key, value)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    return unreal.load_asset(path)


def make_all(force=False):
    made = [name for name in SOUNDS if make(name, force)]
    unreal.log("Animal sounds ready: {}".format(", ".join(made)))
    return made
