# Mood

A [Schwung](https://github.com/charlesvestal/schwung) effect for Ableton Move. One knob turns a finished song from sad to happy, or back, while it plays. The voice, the guitars and the bass all change together.

> **Not yet tried on a real Move.** It is tested in Schwung's own signal chain on a computer. Back up sets you care about first.

## Install

In Schwung Manager (`http://move.local:7700`), choose **Install Custom Module**. Paste this repository's address, or upload `mood-module.tar.gz`.

Needs Schwung 1.11.0 or newer.

## Play

1. In a Schwung slot, choose where the song comes from: AirPlay, Radio Garden, Line In, or anything else that plays.
2. Add **Mood** as an effect after it.
3. Start the song, and turn **Mood**.

| Knob | What it does |
| --- | --- |
| **Mood** | Dark, Sad, Blue, **Off**, Warm, Happy, Dream |
| **Key** | The home note of the song. **Auto** finds it |
| **Heard** | The key it hears right now |

The six moods are scales, in order from dark to bright: phrygian, minor, dorian, mixolydian, major and lydian. Each differs from the next by a single note. On Off, nothing is changed at all.

## Good to know

- **If it sounds wrong, the home note is wrong.** Turn Key until the song sounds right.
- **Auto needs 10 to 30 seconds** of a song. It listens while Mood is Off too. After a pause it starts afresh with the next song.
- **A song in a major key** hardly changes on Happy, and one in a minor key hardly changes on Sad. Turn the other way.
- **The sound comes out 0.23 seconds late.** That is fine for a song, but too slow for playing through.
- **To keep the new version**, sample it with Schwung's sampler (Shift + Sample).
- **It is not perfect.** In dense music you can hear some roughness, since the notes are taken out of a finished mix.

## How good is it?

Measured on a computer:

| | |
| --- | --- |
| Home note right with Auto, from 10 to 90 seconds into a song | 90 % of the time. Right nearly all the time in 29 of 35 songs |
| Distance from a real recording in the other mood | about 2.7 dB, against 6.1 dB if nothing is done |

The songs are by Josh Woodward, and their keys were worked out by another program from the whole song. The distance is measured on synthetic music, where the true answer is known.

## Build it yourself

You need Python and Schwung's sources.

```sh
pip install ziglang==0.14.1
git clone --depth 1 --branch v1.12.0 https://github.com/charlesvestal/schwung ../schwung
./build.sh ../schwung/src/
```

`build.sh` builds for Move, tests the sound, runs the module in Schwung's own signal chain and packs `mood-module.tar.gz`.

To release, set `version` in `mood/module.json` and push a tag with the same number, such as `v0.1.0`. GitHub builds, tests, attaches the package and updates `release.json`.

## How it works

- `src/mood.h`: the sound. It takes the music apart into partials, finds which note each one belongs to, and shifts only those that belong to the third, the sixth and the seventh, by a semitone. It also finds the key and the tuning.
- `src/mood.cpp`: the knobs, and a thread that does the heavy part.
- `tests/`: tones where every note is known, and the module in Schwung's chain.

## Credits

The way of shifting one partial at a time is from Jean Laroche and Mark Dolson, *New phase-vocoder techniques for pitch-shifting, harmonizing and other exotic effects* (1999). The key is found with the profiles in David Temperley's *The Cognition of Basic Musical Structures* (2001). The headers in `src/host/` are from Schwung, © Charles Vestal, MIT (see `src/host/LICENSE-schwung`).

MIT license.
