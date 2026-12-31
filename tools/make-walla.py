#!/usr/bin/env python3
"""The other end of a Ryder's phone call: short bits of casual chatter by ten voices, as a phone's small earpiece gives it.
make-walla.py kokoro.onnx voices.bin pocket-model-dir workdir: speaks them (workdir/VOICE_NN.wav, 24 kHz, clean; those there stay)
make-walla.py --embed workdir data.h table.h: filters them and writes what the plugin embeds.
Spoken by the Pocket TTS model (Kyutai, CC BY 4.0; ONNX files from sherpa-onnx's tts-models release), which takes its voices from
a sentence by a Kokoro voice each (Apache 2.0): nobody real is imitated. Only filters, no distortion: no bass,
a lift in the middle, soft highs. Needs numpy, scipy, soundfile; for speaking also kokoro-onnx and sherpa-onnx."""
import glob, os, re, sys
import numpy as np
import soundfile as sf
from scipy.signal import butter, lfilter, resample_poly, sosfilt, sosfiltfilt

RATE, KEPT = 24000, 8000  # Hz: spoken; embedded
LOW, HIGH = 600, 2000     # Hz: what an earpiece at someone's ear lets through
LIFT = 1500, 5, 1.0       # Hz, dB, Q
LOUD = 0.025              # as heard: RMS with the ear's (A) weighting
GIRL = "Yeah, no, I know, right? I was like, um, okay, whatever, and then he just, like, left. So, I don't know."
GUY = "Nah, man, I'm just, uh, sitting here, you know. It's, like, whatever. I dunno, we'll see how it goes, I guess."
VOICES = {  # name: Kokoro voice, its speed, its sentence, and what it says
    "woman1": ("af_sky", 1.15, GIRL, [
        "Uh huh.", "No way!", "I know. I know!", "Mm, yeah, no, totally.",
        "Wait, wait, hold on, what did he say?", "Oh my god, that's, like, so typical.",
        "So then I'm, like, standing there, right, and nobody even, like, looks at me.",
        "And she's all, um, oh, it's not a big deal, and I'm like, well, kind of?",
        "Anyway, I dunno, I just, I thought you should know, I guess.",
        "No, yeah, he texted me, like, three times, and I just, I didn't even answer.",
        "I mean, it was fun, but, like, also kind of weird? You know what I mean?",
        "He said he'd call me back, and, um, it's been, like, a week, so, you know.",
        "And I was gonna wear the blue one, but then, like, my mom borrowed it, so.",
        "Okay, so don't tell anyone, but, um, I think they're, like, moving in together.",
        "No, I'm not doing anything. I'm just, like, laying on the couch.",
        "It's, like, twenty minutes away, but with the traffic, I dunno, it takes forever.",
        "She was so nice about it, though. Like, she didn't even, um, she didn't even get mad.",
        "Yeah, and the coffee there is, like, really bad, but, um, the people are cute.",
        "I just feel like, I dunno, if he wanted to come, he would've, like, come, right?",
        "Oh, and I found my keys! They were, like, in the fridge. Don't ask."]),
    "woman2": ("af_bella", 1.12, GIRL, [
        "Yeah.", "Oh, okay.", "Seriously?", "Ugh, I can't even.",
        "Well, did you, did you ask her about it?", "Okay, but, like, whose idea was that?",
        "I'm just, I'm in the kitchen, and I'm trying to, um, find the thing, and it's not here.",
        "So we went to that place, the one by the, um, by the water, and it was packed.",
        "No, honey, no, listen, it's gonna be fine, okay? It always is.",
        "And then the dog, oh my god, the dog just, he eats the whole thing!",
        "I dunno, maybe Thursday? Or, um, no, wait, Friday. Friday's better.",
        "Your brother called, and he, um, he wants to know if you're bringing the chairs.",
        "So I look over, and it's, like, everywhere, all over the floor, and I just, I start laughing.",
        "Yeah, no, she's doing better. She's, um, she's walking and everything.",
        "I got the, um, the good bread, you know, from the, the guy on the corner.",
        "Okay, but you have to, like, actually call them, you can't just, um, wait.",
        "And I'm thinking, well, that's a little rude, but, um, I didn't say anything.",
        "It rained the whole time, the whole time, and we just, we played cards.",
        "Oh, before I forget, um, they moved the thing, it's at, like, six now.",
        "He's so big now, you wouldn't even, you wouldn't recognize him, I swear."]),
    "woman3": ("af_kore", 1.08, GIRL, [
        "Hm.", "Right, right.", "Are you kidding me?", "Oh, for sure, yeah.",
        "And, uh, how was the, how was the drive?", "No, no, that's not what I meant.",
        "It's just, it's been a long week, you know, and I'm, like, so done.",
        "Yeah, so my sister's, um, she's coming down, and she wants to see everything.",
        "I told him, I said, look, you can't just, like, show up whenever you want.",
        "Mm, I haven't decided yet. I might just, um, stay in, honestly.",
        "Hah, no, you didn't! Oh my god, tell me everything.",
        "So the guy at the desk goes, um, do you have a reservation? And I'm like, yes!",
        "I was up till, like, three, just, um, just watching the dumbest show.",
        "Well, if you want, we could, um, we could go together, like, I could pick you up.",
        "It's not that I don't like her, it's just, um, she talks so much, you know?",
        "They changed the whole menu, and now it's, like, all tiny little plates.",
        "And I said, fine, okay, but you're, um, you're paying for parking.",
        "I've been meaning to, like, clean out the garage, but, um, it's a lot.",
        "Yeah, he's still doing the, um, the music thing. I mean, good for him, right?",
        "I lost my, um, my sunglasses again. That's, like, the third pair this month."]),
    "man1": ("am_puck", 1.12, GUY, [
        "Yeah, yeah.", "Dude, what?", "Nah, no way.", "Uh, I guess, yeah.",
        "Wait, so, so what'd you tell him?", "Man, that's, that's crazy.",
        "So I'm, I'm driving, right, and this guy just, like, he cuts me off, man!",
        "And I'm like, bro, are you, are you even looking? He doesn't care.",
        "I dunno, I was, uh, I was gonna watch the game, maybe order some food.",
        "No, listen, listen, it's, it's not even about the money, you know?",
        "Alright, well, uh, just, just hit me up when you get there, I guess.",
        "And then it starts pouring, like, out of nowhere, and we're, uh, we're just stuck there.",
        "Yeah, I'm at the gym, well, I'm, I'm in the parking lot. I'm thinking about it.",
        "He's got this, uh, this new truck, and he, like, won't shut up about it, man.",
        "Nah, I'm good, I'm good, I just, uh, I just woke up, like, an hour ago.",
        "So I open the door, right, and there's, like, this huge lizard, just, uh, sitting there.",
        "We should, uh, we should do something this weekend. Like, the beach or whatever.",
        "I told her I'd be there at eight, and it's, uh, it's kinda nine now, so.",
        "Bro, I ate, like, four of those, and I, uh, I still feel it, man.",
        "It's right next to the, uh, the place with the big fish. You know the one."]),
    "man2": ("am_michael", 1.12, GUY, [
        "Oh, nice.", "For real?", "Yeah, no, I hear you.",
        "Uh, what time was that, again?", "I mean, it's not, it's not great.",
        "So the boss comes in, and he's, uh, he's all smiles, and I'm like, oh no.",
        "Yeah, the car's, um, it's making that noise again. I dunno, man.",
        "Look, I'll, I'll call him tomorrow, okay? I just, I got a lot going on.",
        "We used to go there, like, all the time, and now it's, uh, it's a parking lot.",
        "Hah! No, that's, that's hilarious. Did he, did he really say that?",
        "I gotta, uh, I gotta fix the sink first, and then, you know, then we'll see.",
        "She wants to paint the, uh, the whole house, like, yellow. I said, sure, fine.",
        "So I waited on the phone for, like, an hour, and then they, uh, they hung up.",
        "You remember Dave? Yeah, he's, uh, he's selling boats now. Boats!",
        "Yeah, I was gonna say, it's, uh, it's cheaper if you just, like, do it yourself.",
        "The kids are good. They're, uh, they're loud, but they're good.",
        "I put it in the, uh, the calendar, and then I, like, forgot about the calendar.",
        "Well, tell him I said, uh, I said congrats, and he still owes me lunch.",
        "It's supposed to be hot again, so, uh, I dunno, bring some water or something."]),
    "man3": ("am_liam", 1.1, GUY, [
        "Yep.", "Huh. Okay.", "Come on, man!", "Nope, nope, not happening.",
        "Hey, did you, uh, did you get my message?", "Well, that's what I said!",
        "I'm telling you, man, it was, like, this big. Nobody believes me.",
        "So we're out on the boat, right, and the, uh, the engine just, it quits.",
        "Nah, she's, she's good, she's good. She says hi, by the way.",
        "I was like, sir, sir, that's, that's not even my order, you know?",
        "Eh, whatever, it's, it's fine. We'll, uh, we'll figure it out.",
        "And he looks at me, and I look at him, and, uh, nobody says a word, man.",
        "Yeah, we lost. We lost bad. It was, uh, it was over by, like, halftime.",
        "I'm not saying it's his fault, I'm just, uh, I'm just saying, he was there.",
        "So my cousin's got this, uh, this idea, right, and it's, like, a terrible idea.",
        "I can bring the, uh, the cooler, but somebody else has gotta get the ice.",
        "Hold on, hold on, I got, uh, I got another call. Nah, forget it, it's nobody.",
        "They want, like, forty bucks to park there now. Forty! I just, uh, I went home.",
        "Man, I haven't been there in, like, uh, five years? Is it still open?",
        "Alright, so, uh, take the second left, not the first one, everybody takes the first one."]),
}


# The accents: how the reference sentence is pronounced (IPA, from the American pronunciation); the Pocket model picks it up from there.
def latino(p):  # the five vowels of Spanish, s for z, b for v, d and t for th, a tapped r
    for a, b in (("dʒ", "j"), ("ɚ", "eɾ"), ("ɜː", "eɾ"), ("ɝ", "eɾ"), ("æ", "a"), ("ʌ", "a"), ("ɐ", "a"), ("ə", "e"), ("ɪ", "i"),
                 ("ʊ", "u"), ("ɛ", "e"), ("ɔ", "o"), ("ɑ", "a"), ("z", "s"), ("ʒ", "ʃ"), ("v", "b"), ("ð", "d"), ("θ", "t"),
                 ("ɹ", "ɾ"), ("ŋ", "n"), ("ː", ""), ("h", "x")):
        p = p.replace(a, b)
    return p


def aave(p):  # African American English: d and v for th, a long a for i, no r at the end of a syllable, fewer final consonants, pin for pen
    p = re.sub(r"(?<![a-z\u0250-\u02afˈˌː])ð", "d", p).replace("ð", "v")
    p = re.sub(r"θ(?=\W|$)", "f", p).replace("aɪ", "aː").replace("ɪŋ", "ɪn")
    p = re.sub(r"(ɔː?|ɑː?|ɛ|ɪ)ɹ(?=\W|$)", r"\1ə", p).replace("ɚ", "ə")
    return re.sub(r"ɛ(?=[nm])", "ɪ", re.sub(r"(s|n|l)(t|d)(?=\s)", r"\1", p))


COUSIN = "Ay, no, mira, I was just talking to my cousin, you know, and she told me the whole thing. So I don't know, we'll see what happens, right?"
BROTHER = "Nah, for real though, I was just telling my brother that this morning. We was sitting right there, and I'm like, man, I don't even know, you feel me?"
VOICES.update({
    "woman_latin": ("ef_dora", 1.1, COUSIN, [
        "Uh huh, uh huh.", "No, really?", "Okay, okay.", "Wait, he said what?",
        "Did you eat already?", "No, no, no, listen to me, listen.",
        "So my cousin calls me, right, and she's like, you need to come over here right now.",
        "It's fine, we're gonna do it on Sunday, after everybody eats.",
        "And my mom, you know how she is, she made food for, like, forty people.",
        "I told him, meera, if you're gonna be late, then just call me, that's it.",
        "She has the keys, no, wait, I have the keys. Oh my god, I have the keys.",
        "The little one started school already, can you believe that? He looks so handsome.",
        "I got off work at six, and then, um, the bus never came, so I walked.",
        "And everybody was dancing, even my uncle, with his bad knee and everything.",
        "No, she's not mad, she's just, um, she's just quiet. That's worse.",
        "They want me to work Saturday again, and I said, no, I have a baptism.",
        "You have to put a little bit of lime in it. Trust me. It's different.",
        "I'm looking at the apartment tomorrow, it has, like, a balcony and everything.",
        "Okay, but don't tell him I told you, because then he's gonna call me.",
        "I sent you the picture, you didn't see it? Look at it, look at it right now."], latino),
    "man_latin": ("em_alex", 1.08, COUSIN, [
        "Yeah, yeah, yeah.", "No, man.", "Serious?", "Okay, tell me.",
        "And what did the guy say?", "That's what I'm telling you!",
        "So we're there since, like, seven in the morning, and nobody opens the door.",
        "My brother has the truck, so, you know, we just put everything in the back.",
        "No, it's the alternator, it's always the alternator with that car.",
        "I said, boss, I can do Friday, but Saturday is my daughter's birthday.",
        "They played so bad, man, so bad. My father turned off the TV.",
        "Come by the house later, we're gonna put some meat on the grill.",
        "I was looking for you, I called you, like, three times, where were you?",
        "The guy wants two thousand for it, and it doesn't even have a radio.",
        "My grandmother, she's ninety, and she still beats everybody at dominoes.",
        "No, I'm in the car, somebody's driving me. Yeah, like a boss.",
        "It was raining so hard, you couldn't see nothing, nothing at all.",
        "You know the bakery on the corner? They closed it, man. I almost cried.",
        "I'll bring the ice, you bring the music, and my cousin brings the problems.",
        "Alright, alright, but don't forget to tell your wife I said hello."], latino),
    "woman_aave": ("af_nova", 1.05, BROTHER, [
        "Mm-hm.", "Girl, what?", "Stop playing.", "Right, right, right.",
        "Now who told you that?", "Okay, but did she say sorry though?",
        "Girl, I been told her that. She ain't trying to hear nobody.",
        "And he's looking at me like I'm the one who did it. I said, okay, bet.",
        "My auntie made the mac and cheese, so you already know I went back twice.",
        "I just got my hair done, so, no, ma'am, I'm not getting in nobody's pool.",
        "She been working on that degree for three years, and she finally done. I'm so proud.",
        "We was supposed to leave at noon. It was four o'clock, and he's still in the shower.",
        "I'm not even mad, I'm just tired. I'ma go home and put my feet up.",
        "They had a line all the way around the corner, and I said, nope, not today.",
        "And the baby just started laughing, and then everybody started laughing.",
        "You know I don't be answering no numbers I don't know.",
        "He's sweet, though. He be texting me good morning and everything.",
        "I told my manager, I love y'all, but I'm off at five, and I mean five.",
        "Well, tell your mama I said hey, and I still got her dish.",
        "I'm finna be there in ten minutes, so be outside. I'm serious."], aave),
    "man_aave": ("am_onyx", 1.08, BROTHER, [
        "Yeah, for sure.", "Nah, for real?", "Oh, word?", "Already.",
        "So what they say?", "Man, that's what I'm saying!",
        "I ain't gonna lie, it was way better than I thought it was gonna be.",
        "He been talking about that boat all year, and he can't even swim.",
        "We was up by twelve, bro, twelve, and we still lost. I had to turn it off.",
        "My pops still got that same car, and it still run better than mine.",
        "Nah, I'm chilling, I'm just riding right now. What you got going on?",
        "She said she's on her way. That means she's still in the house.",
        "I got the job, man. Yeah! I start on Monday. I appreciate you.",
        "They be charging fifteen dollars for a sandwich now. A sandwich, bro.",
        "I told him, you ain't gotta do all that, just be on time.",
        "You coming through Sunday? My sister's cooking, so come hungry.",
        "My barber moved across town, and I'm still driving over there. I have to.",
        "Little man scored two goals, you should've seen him. He ain't stopped talking about it.",
        "I'm not worried about it, it's gonna work out. It always do.",
        "Alright, bet. Hit me when you get home, so I know you good."], aave),
})


def trimmed(y):
    loud = np.flatnonzero(np.abs(y) > 0.015 * np.abs(y).max())
    return y[max(0, loud[0] - RATE // 40):loud[-1] + RATE // 15]


def speak(kokoro_model, kokoro_voices, d, out):
    import sherpa_onnx as so
    from kokoro_onnx import Kokoro
    kokoro = Kokoro(kokoro_model, kokoro_voices)
    d += "/"
    tts = so.OfflineTts(so.OfflineTtsConfig(model=so.OfflineTtsModelConfig(num_threads=4, pocket=so.OfflineTtsPocketModelConfig(
        lm_flow=d + "lm_flow.onnx", lm_main=d + "lm_main.onnx", encoder=d + "encoder.onnx", decoder=d + "decoder.onnx",
        text_conditioner=d + "text_conditioner.onnx", vocab_json=d + "vocab.json", token_scores_json=d + "token_scores.json"))))
    for name, (voice, speed, sentence, lines, *accent) in VOICES.items():
        g = so.GenerationConfig()
        if accent:
            said = accent[0](kokoro.tokenizer.phonemize(sentence, "en-us"))
            said = "".join(c for c in said if c in kokoro.tokenizer.vocab)
            y, g.reference_sample_rate = kokoro.create(said, voice=voice, speed=speed, is_phonemes=True)
        else:
            y, g.reference_sample_rate = kokoro.create(sentence, voice=voice, speed=speed, lang="en-us")
        g.reference_audio, g.num_steps = y.tolist(), 4
        for i, line in enumerate(lines):
            path = f"{out}/{name}_{i:02}.wav"
            if os.path.exists(path):
                continue
            a = tts.generate(line, g)
            assert a.sample_rate == RATE
            sf.write(path, trimmed(np.array(a.samples)), RATE, subtype="PCM_16")


def lifted(y, hz, db, q):
    a, w = 10 ** (db / 40), 2 * np.pi * hz / RATE
    s, c = np.sin(w) / (2 * q), -2 * np.cos(w)
    return lfilter(np.array([1 + s * a, c, 1 - s * a]) / (1 + s / a), np.array([1 + s / a, c, 1 - s / a]) / (1 + s / a), y)


def loudness(z):
    f2 = np.fft.rfftfreq(len(z), 1 / RATE) ** 2
    weight = 1.2589 * 12194**2 * f2**2 / ((f2 + 20.6**2) * np.sqrt((f2 + 107.7**2) * (f2 + 737.9**2)) * (f2 + 12194**2))
    w = np.fft.irfft(np.fft.rfft(z) * weight, len(z))
    return np.sqrt(np.mean(w[np.abs(w) > 0.02 * np.abs(w).max()] ** 2))


def phoned(y):
    y = np.concatenate([np.zeros(RATE // 25), y, np.zeros(RATE // 10)])
    z = sosfilt(butter(3, LOW, "high", fs=RATE, output="sos"), y)
    z = lifted(sosfiltfilt(butter(2, HIGH, "low", fs=RATE, output="sos"), z), *LIFT)
    level = np.sqrt(sosfiltfilt(butter(1, 3, "low", fs=RATE, output="sos"), z ** 2).clip(1e-9))
    z *= (np.maximum(level, 0.15 * level.max()) / level.max()) ** -0.35  # a phone evens out the level, slowly
    heard = np.sqrt(np.convolve(z ** 2, np.ones(RATE // 50) / (RATE // 50), "same"))
    heard = np.flatnonzero(heard > 0.05 * np.percentile(heard, 90))  # no silence before the first word and after the last
    z = z[max(0, heard[0] - RATE // 50):heard[-1] + RATE // 25]
    z = resample_poly(z * LOUD / loudness(z), KEPT, RATE)
    z *= min(1, 0.4 / np.abs(z).max())
    k = KEPT // 50
    z[:k] *= np.linspace(0, 1, k)
    z[-k:] *= np.linspace(1, 0, k)
    return np.round(z * 32767).astype(int)


def embed(work, data, table):
    clips = [(v, f, phoned(sf.read(f)[0])) for v in VOICES for f in sorted(glob.glob(f"{work}/{v}_*.wav")) if sf.info(f).duration > 0.3]  # (one "Yep." came out as a click)
    first = []
    with open(data, "w") as f:
        f.write("// Generated by tools/make-walla.py. Do not edit. Mono 16-bit sound, one phrase after the other (their lengths: src/core/walla.h).\n#pragma once\n\n")
        f.write(f"constexpr int kWallaRate = {KEPT};  // Hz\nalignas(4) static const short kWalla[{sum(len(c) for _, _, c in clips)}] = {{\n")
        every = np.concatenate([c for _, _, c in clips])
        for i in range(0, len(every), 40):
            f.write(",".join(map(str, every[i:i + 40])) + ",\n")
        f.write("};\n")
    with open(table, "w") as f:
        f.write("// Generated by tools/make-walla.py. Do not edit. What the other end of a phone call says: the voices and their phrases.\n#pragma once\n\nnamespace walla {\n\n")
        f.write(f"constexpr int kVoices = {len(VOICES)};\nconstexpr const char* kVoiceNames[kVoices] = {{{', '.join(chr(34) + v + chr(34) for v in VOICES)}}};\n")
        f.write("struct Phrase { int voice, samples, ms; };\n")
        f.write(f"constexpr int kPhrases = {len(clips)};\nconstexpr Phrase kPhrase[kPhrases] = {{\n")
        for v, _, c in clips:
            f.write(f"    {{{list(VOICES).index(v)}, {len(c)}, {len(c) * 1000 // KEPT}}},\n")
        f.write("};\n\n}  // namespace walla\n")


if __name__ == "__main__":
    embed(*sys.argv[2:]) if sys.argv[1] == "--embed" else speak(*sys.argv[1:])
