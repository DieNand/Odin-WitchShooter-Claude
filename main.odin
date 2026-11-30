package main

// WITCH SHOOTER
// A small vertical shoot 'em up written in Odin + raylib.
//
// Controls: Arrow keys move, Z shoots (hold for auto-fire).
// One hit kills. Six scripted waves followed by a boss.
//
// Everything is deterministic: the simulation runs on a fixed 60 Hz timestep
// and no gameplay code uses randomness, so every run plays out identically
// (enemy aimed shots still aim at wherever *you* are).
//
// All sprites are pixel-art strings turned into textures at startup and all
// audio (music + sound effects) is synthesized at startup, so the game needs
// no asset files.

import "core:fmt"
import "core:math"
import "core:os"
import rl "vendor:raylib"

W :: 480
H :: 720
DT :: f32(1.0 / 60.0)
RATE :: 44100

PLAYER_R :: f32(3.5)      // player hitbox radius (small, shown as a glowing dot)
PLAYER_SPEED :: f32(255)
SHOT_SPEED :: f32(640)
SHOT_COOLDOWN :: f32(0.085)

PI :: f32(math.PI)
TAU :: f32(math.TAU)

Vec2 :: rl.Vector2

COL_PURPLE :: rl.Color{205, 95, 255, 255}
COL_RED :: rl.Color{255, 70, 90, 255}
COL_ORANGE :: rl.Color{255, 150, 40, 255}
COL_CYAN :: rl.Color{80, 230, 255, 255}
COL_PINK :: rl.Color{255, 110, 200, 255}
COL_YELLOW :: rl.Color{255, 230, 90, 255}
COL_GREEN :: rl.Color{120, 255, 140, 255}
COL_WHITE :: rl.Color{245, 245, 255, 255}

// ---------------------------------------------------------------------------
// Small math helpers
// ---------------------------------------------------------------------------

smoothstep :: proc(a, b, x: f32) -> f32 {
	k := clamp((x - a) / (b - a), 0, 1)
	return k * k * (3 - 2 * k)
}

ease_out :: proc(x: f32) -> f32 {
	k := clamp(x, 0, 1)
	return 1 - (1 - k) * (1 - k) * (1 - k)
}

lerp_v :: proc(a, b: Vec2, k: f32) -> Vec2 {return a + (b - a) * k}
lerp_f :: proc(a, b, k: f32) -> f32 {return a + (b - a) * k}
vlen :: proc(v: Vec2) -> f32 {return math.sqrt(v.x * v.x + v.y * v.y)}
dir_of :: proc(a: f32) -> Vec2 {return {math.cos(a), math.sin(a)}}
angle_to :: proc(from, to: Vec2) -> f32 {
	d := to - from
	return math.atan2(d.y, d.x)
}
with_alpha :: proc(c: rl.Color, a: f32) -> rl.Color {
	r := c
	r.a = u8(clamp(a, 0, 1) * 255)
	return r
}

// Deterministic LCG. Used for audio noise and purely cosmetic effects only.
Rng :: struct {
	s: u32,
}

rng_next :: proc(r: ^Rng) -> f32 {
	r.s = r.s * 1664525 + 1013904223
	return f32(r.s >> 8) / f32(1 << 24) * 2 - 1
}

// ---------------------------------------------------------------------------
// Sprites (pixel art defined as strings)
// ---------------------------------------------------------------------------

Sprite :: struct {
	tex, white: rl.Texture2D,
	w, h:       int,
}

pal :: proc(c: u8) -> rl.Color {
	switch c {
	case 'k': return {20, 12, 28, 255}
	case 'p': return {92, 44, 140, 255}
	case 'P': return {165, 100, 220, 255}
	case 'G': return {60, 150, 70, 255}
	case 'y': return {255, 222, 90, 255}
	case 'o': return {245, 140, 40, 255}
	case 'O': return {175, 80, 20, 255}
	case 'w': return {240, 240, 250, 255}
	case 'E': return {170, 170, 195, 255}
	case 'e': return {110, 105, 130, 255}
	case 'r': return {230, 40, 70, 255}
	case 'b': return {110, 65, 35, 255}
	case 'B': return {180, 120, 60, 255}
	case 'c': return {100, 220, 255, 255}
	case 's': return {250, 214, 178, 255}
	}
	return {0, 0, 0, 0}
}

WITCH_ROWS := [?]string {
	"......kk........",
	".....kPpk.......",
	".....kPppk......",
	"....kPpppk......",
	"....kPppppk.....",
	"..kkkkyyyykkkk..",
	".kpppppppppppppk",
	"..kkrsssssssrkk.",
	"...krskssksrk...",
	"...krssssssrk...",
	"....kpPPPPpk....",
	"BBBkpppPPpppkBBo",
	"bbbbkppppppkyoyo",
	"....kkpppkkkoyoy",
	".....kk..kk...o.",
	"................",
}

BAT_ROWS := [?]string {
	"kk....k..k....kk",
	"kPk...kkkk...kPk",
	"kPPk.kPrrPk.kPPk",
	"kPPPkPPPPPPkPPPk",
	"kPPPPPPppPPPPPPk",
	".kPPkkPwwPkkPPk.",
	"..kk..kwwk..kk..",
}

GHOST_ROWS := [?]string {
	"....kkkkkk....",
	"..kkwwwwwwkk..",
	".kwwwwwwwwwwk.",
	".kwwwwwwwwwwk.",
	"kwwkkwwwwkkwwk",
	"kwwkkwwwwkkwwk",
	"kwwwwwwwwwwwwk",
	"kwwwwkkkkwwwwk",
	"kwwwwkrrkwwwwk",
	"kwwwwwkkwwwwwk",
	"kwwwwwwwwwwwwk",
	"kcwwwwwwwwwwck",
	"kwwkwwkkwwkwwk",
	".kk.kk..kk.kk.",
}

PUMPKIN_ROWS := [?]string {
	".......Gk.......",
	"......kGGk......",
	"...kkkkkkkkkk...",
	"..kooOooooOook..",
	".kooOooooooOook.",
	"kooykyooooykyook",
	"kooyyyooooyyyook",
	"kooOoooyyoooOook",
	"kooyyyyyyyyyyook",
	"kooykyykyykyyook",
	"kooOoyyyyyyoOook",
	".kooOooooooOook.",
	".kkooooooooookk.",
	"...kkkkkkkkkk...",
}

EYE_ROWS := [?]string {
	"....kkkkkk....",
	"..kkwwwwwwkk..",
	".kwwwwwwwwwwk.",
	"kwwwwrrrrwwwwk",
	"kwwwrccccrwwwk",
	"kwwwrckkcrwwwk",
	"kwwwrckkcrwwwk",
	"kwwwrccccrwwwk",
	"kwrwwrrrrwwrwk",
	".kwrwwwwwwrwk.",
	"..kkwwwwwwkk..",
	"....kkkkkk....",
}

SKULL_ROWS := [?]string {
	"...kkkkkkkk...",
	"..kEEEEEEEEk..",
	".kEwwwwwwwwEk.",
	"kEwwwwwwwwwwEk",
	"kwwkkkwwkkkwwk",
	"kwkkrkwwkrkkwk",
	"kwwkkkwwkkkwwk",
	"kEwwwwkkwwwwEk",
	".kEwwwwwwwwEk.",
	"..kwwkwwkwwk..",
	"..kkkkkkkkkk..",
}

// Left half only; mirrored at load time into a 32 px wide sprite.
BOSS_HALF_ROWS := [?]string {
	"k...............",
	"ke..............",
	"kEe.............",
	".kEe.........k..",
	".kEEe.......kyk.",
	"..kEEe..k..kyyyk",
	"..kEEEekyk.kyyyy",
	"...kEEEkyyyyyyyy",
	"...kkEEkyryyyryy",
	"....kkkkkkkkkkkk",
	"...kpppppppppppp",
	"..kpPPpppppppppp",
	".kpPPppppppppppp",
	".kpPpkkkkkpppppp",
	"kpPppkrrrrkppppp",
	"kpPpkryyyyrkpppp",
	"kpPpkrywwyrkpppp",
	"kpPpkryyyyrkpppp",
	"kpPppkrrrrkppppp",
	"kppppkkkkkpppppp",
	".kppppppppppppkk",
	".kpppppppppppkrr",
	"..kppkkkkkkkkkkk",
	"..kpkwkwkwkwkwkw",
	"...kpkrrrrrrrrrr",
	"....kpkwkwkwkwkw",
	".....kkkkkkkkkkk",
	".......kpppppppp",
	"........kkkkkkkk",
}

BOLT_ROWS := [?]string {
	"..c..",
	".cwc.",
	".cwc.",
	"cwwwc",
	".cwc.",
	"..c..",
}

spr_witch, spr_bat, spr_ghost, spr_pumpkin, spr_eye, spr_skull, spr_boss, spr_bolt: Sprite

make_sprite :: proc(rows: []string, mirror := false) -> Sprite {
	h := len(rows)
	w := 0
	for r in rows do w = max(w, len(r))
	fw := mirror ? w * 2 : w
	img := rl.GenImageColor(i32(fw), i32(h), rl.BLANK)
	wimg := rl.GenImageColor(i32(fw), i32(h), rl.BLANK)
	for r, y in rows {
		if len(r) != w do fmt.eprintfln("sprite row %d has width %d, expected %d: %s", y, len(r), w, r)
		for x in 0 ..< len(r) {
			c := pal(r[x])
			if c.a == 0 do continue
			rl.ImageDrawPixel(&img, i32(x), i32(y), c)
			rl.ImageDrawPixel(&wimg, i32(x), i32(y), rl.WHITE)
			if mirror {
				rl.ImageDrawPixel(&img, i32(fw - 1 - x), i32(y), c)
				rl.ImageDrawPixel(&wimg, i32(fw - 1 - x), i32(y), rl.WHITE)
			}
		}
	}
	s := Sprite {
		tex   = rl.LoadTextureFromImage(img),
		white = rl.LoadTextureFromImage(wimg),
		w     = fw,
		h     = h,
	}
	rl.SetTextureFilter(s.tex, .POINT)
	rl.SetTextureFilter(s.white, .POINT)
	rl.UnloadImage(img)
	rl.UnloadImage(wimg)
	return s
}

load_sprites :: proc() {
	spr_witch = make_sprite(WITCH_ROWS[:])
	spr_bat = make_sprite(BAT_ROWS[:])
	spr_ghost = make_sprite(GHOST_ROWS[:])
	spr_pumpkin = make_sprite(PUMPKIN_ROWS[:])
	spr_eye = make_sprite(EYE_ROWS[:])
	spr_skull = make_sprite(SKULL_ROWS[:])
	spr_boss = make_sprite(BOSS_HALF_ROWS[:], mirror = true)
	spr_bolt = make_sprite(BOLT_ROWS[:])
}

draw_sprite :: proc(s: Sprite, pos: Vec2, scale: f32, flash := false, tint := rl.WHITE, rot: f32 = 0, sx: f32 = 1, sy: f32 = 1) {
	tex := flash ? s.white : s.tex
	src := rl.Rectangle{0, 0, f32(s.w), f32(s.h)}
	dw := f32(s.w) * scale * sx
	dh := f32(s.h) * scale * sy
	rl.DrawTexturePro(tex, src, {pos.x, pos.y, dw, dh}, {dw / 2, dh / 2}, rot, tint)
}

// ---------------------------------------------------------------------------
// Audio synthesis
// ---------------------------------------------------------------------------

music: rl.Music
music_bytes: []u8 // must stay alive while the music stream is used

snd_shoot, snd_hit, snd_death, snd_big, snd_warning, snd_phase, snd_win: rl.Sound
snd_explode: [4]rl.Sound
explode_idx: int

midi_freq :: proc(n: int) -> f32 {
	return 440 * math.pow(f32(2), f32(n - 69) / 12)
}

// 8 bars of 16th notes. >0 = new note (MIDI), 0 = hold, -1 = silence.
LEAD := [128]int {
	// Am
	76, 0, -1, 76, 74, 0, 72, 0, 69, 0, 72, 0, 76, 0, 81, 0,
	// F
	79, 0, 77, 0, 76, 0, 72, 0, 77, 0, 0, 0, 76, 0, 72, 0,
	// G
	74, 0, -1, 74, 72, 0, 71, 0, 67, 0, 71, 0, 74, 0, 79, 0,
	// E
	76, 0, 0, 0, 80, 0, 0, 0, 76, 0, 74, 0, 71, 0, 68, 0,
	// Am arpeggio
	69, 72, 76, 81, 76, 72, 69, 72, 76, 81, 84, 81, 76, 72, 69, 72,
	// F arpeggio
	65, 69, 72, 77, 72, 69, 65, 69, 72, 77, 81, 77, 72, 69, 65, 69,
	// G arpeggio
	67, 71, 74, 79, 74, 71, 67, 71, 74, 79, 83, 79, 74, 71, 67, 71,
	// E turnaround
	76, 0, 80, 0, 83, 0, 80, 0, 88, 0, 0, 0, 0, 0, -1, 0,
}

BASS_ROOTS := [8]int{45, 41, 43, 40, 45, 41, 43, 40}

wav_from_samples :: proc(samples: []i16) -> []u8 {
	w32 :: proc(b: []u8, off: int, v: u32) {
		b[off] = u8(v); b[off + 1] = u8(v >> 8); b[off + 2] = u8(v >> 16); b[off + 3] = u8(v >> 24)
	}
	w16 :: proc(b: []u8, off: int, v: u16) {
		b[off] = u8(v); b[off + 1] = u8(v >> 8)
	}
	data_bytes := len(samples) * 2
	buf := make([]u8, 44 + data_bytes)
	copy(buf[0:], "RIFF")
	w32(buf, 4, u32(36 + data_bytes))
	copy(buf[8:], "WAVE")
	copy(buf[12:], "fmt ")
	w32(buf, 16, 16)
	w16(buf, 20, 1) // PCM
	w16(buf, 22, 1) // mono
	w32(buf, 24, RATE)
	w32(buf, 28, RATE * 2)
	w16(buf, 32, 2)
	w16(buf, 34, 16)
	copy(buf[36:], "data")
	w32(buf, 40, u32(data_bytes))
	for s, i in samples {
		v := transmute(u16)s
		buf[44 + i * 2] = u8(v)
		buf[45 + i * 2] = u8(v >> 8)
	}
	return buf
}

build_music :: proc() -> []u8 {
	BPM :: 156.0
	bpm: f32 = BPM
	sps := int(f32(RATE) * 60.0 / bpm / 4.0) // samples per 16th step
	steps := len(LEAD)
	total := sps * steps
	out := make([]f32, total)
	defer delete(out)
	lead_buf := make([]f32, total)
	defer delete(lead_buf)

	rng := Rng{12345}
	FAR :: -10_000_000
	lead_note, lead_start := 0, 0
	bass_note, bass_start := 0, 0
	kick_start, snare_start, hat_start := FAR, FAR, FAR
	hat_amp: f32 = 0
	lead_phase, bass_phase, kick_phase: f32
	prev_noise: f32
	step_sec := f32(sps) / RATE

	for step in 0 ..< steps {
		bar := step / 16
		sb := step % 16
		s0 := step * sps

		v := LEAD[step]
		if v > 0 {
			lead_note = v
			lead_start = s0
		} else if v < 0 {
			lead_note = 0
		}
		if sb % 2 == 0 {
			bass_note = BASS_ROOTS[bar] + ((sb / 2) % 2 == 1 ? 12 : 0)
			bass_start = s0
		}
		if sb == 0 || sb == 6 || sb == 8 || (sb == 11 && bar % 2 == 1) do kick_start = s0
		if sb == 4 || sb == 12 || (bar == 7 && sb >= 13) do snare_start = s0
		hat_start = s0
		hat_amp = sb % 4 == 2 ? 0.09 : 0.035

		for i in s0 ..< s0 + sps {
			x: f32 = 0

			// Lead: 25% pulse wave with a little delayed vibrato.
			if lead_note > 0 {
				dt := f32(i - lead_start) / RATE
				f := midi_freq(lead_note) * (1 + 0.006 * math.sin(dt * 35) * min(dt * 4, 1))
				lead_phase += f / RATE
				if lead_phase >= 1 do lead_phase -= 1
				sq: f32 = lead_phase < 0.25 ? 1 : -1
				env := 0.35 + 0.65 * math.exp(-dt * 7)
				lead_buf[i] = sq * env * 0.12
			}

			// Bass: triangle wave, octave-bouncing eighth notes.
			{
				dt := f32(i - bass_start) / RATE
				if dt < step_sec * 1.8 {
					bass_phase += midi_freq(bass_note) / RATE
					if bass_phase >= 1 do bass_phase -= 1
					tri := 4 * abs(bass_phase - 0.5) - 1
					x += tri * 0.22 * (0.6 + 0.4 * math.exp(-dt * 10))
				}
			}

			// Kick: pitch-swept sine.
			{
				dt := f32(i - kick_start) / RATE
				if dt < 0.3 {
					f := 45 + 140 * math.exp(-dt * 30)
					kick_phase += f / RATE
					x += math.sin(TAU * kick_phase) * 0.5 * math.exp(-dt * 9)
				}
			}

			n := rng_next(&rng)
			// Snare: noise + tone.
			{
				dt := f32(i - snare_start) / RATE
				if dt < 0.25 {
					x += n * 0.2 * math.exp(-dt * 16) + math.sin(TAU * 185 * dt) * 0.14 * math.exp(-dt * 30)
				}
			}
			// Hi-hat: high-passed noise.
			{
				dt := f32(i - hat_start) / RATE
				if dt < 0.05 {
					x += (n - prev_noise) * hat_amp * math.exp(-dt * 70)
				}
			}
			prev_noise = n
			out[i] = x
		}
	}

	// Lead with a 3-step echo, wrapped so the loop is seamless.
	delay := sps * 3
	for i in 0 ..< total {
		out[i] += lead_buf[i] + lead_buf[(i - delay + total) % total] * 0.35
	}

	pcm := make([]i16, total)
	defer delete(pcm)
	for s, i in out do pcm[i] = i16(clamp(s * 0.9, -1, 1) * 32000)
	return wav_from_samples(pcm)
}

sound_from :: proc(samples: []f32) -> rl.Sound {
	pcm := make([]i16, len(samples))
	defer delete(pcm)
	for s, i in samples do pcm[i] = i16(clamp(s, -1, 1) * 32000)
	wave := rl.Wave {
		frameCount = u32(len(pcm)),
		sampleRate = RATE,
		sampleSize = 16,
		channels   = 1,
		data       = raw_data(pcm),
	}
	return rl.LoadSoundFromWave(wave)
}

SFX_Kind :: enum {
	Shoot,
	Hit,
	Explode,
	Big,
	Death,
	Warning,
	Phase,
	Win,
}

build_sfx :: proc(kind: SFX_Kind) -> rl.Sound {
	dur: f32
	switch kind {
	case .Shoot: dur = 0.07
	case .Hit: dur = 0.05
	case .Explode: dur = 0.45
	case .Big: dur = 1.8
	case .Death: dur = 1.1
	case .Warning: dur = 1.4
	case .Phase: dur = 0.9
	case .Win: dur = 1.2
	}
	n := int(dur * RATE)
	buf := make([]f32, n)
	defer delete(buf)
	rng := Rng{u32(kind) * 7919 + 1}
	phase, lp: f32
	for i in 0 ..< n {
		t := f32(i) / RATE
		k := t / dur
		noise := rng_next(&rng)
		x: f32
		switch kind {
		case .Shoot:
			phase += (1500 - 9000 * t) / RATE
			x = (math.mod(phase, 1) < 0.5 ? 1 : -1) * 0.25 * (1 - k)
		case .Hit:
			phase += 420 / RATE
			x = (noise * 0.25 + (4 * abs(math.mod(phase, 1) - 0.5) - 1) * 0.2) * (1 - k)
		case .Explode, .Big:
			decay: f32 = kind == .Big ? 2.0 : 6.0
			a := 0.5 * math.exp(-t * (kind == .Big ? 1.6 : 5)) + 0.03
			lp += (noise - lp) * a
			phase += (55 * math.exp(-t * 2)) / RATE
			x = (lp * 0.9 + math.sin(TAU * phase) * 0.5) * math.exp(-t * decay)
		case .Death:
			phase += (700 * math.exp(-t * 2.5)) / RATE
			lp += (noise - lp) * 0.2
			x = (math.mod(phase, 1) < 0.5 ? 1 : -1) * 0.25 * (1 - k) + lp * 0.5 * math.exp(-t * 4)
		case .Warning:
			f: f32 = int(t / 0.175) % 2 == 0 ? 440 : 330
			phase += f / RATE
			env := min(1, k * 10) * min(1, (1 - k) * 6)
			x = (math.mod(phase, 1) < 0.5 ? 1 : -1) * 0.22 * env
		case .Phase:
			phase += (200 + 1600 * k * k) / RATE
			lp += (noise - lp) * 0.3
			x = ((4 * abs(math.mod(phase, 1) - 0.5) - 1) * 0.35 + lp * 0.2) * (1 - k)
		case .Win:
			notes := [6]int{72, 76, 79, 84, 88, 91}
			idx := min(int(t / 0.1), 5)
			phase += midi_freq(notes[idx]) / RATE
			local := idx < 5 ? t - f32(idx) * 0.1 : t - 0.5
			x = (math.mod(phase, 1) < 0.25 ? 1 : -1) * 0.22 * math.exp(-local * (idx < 5 ? 6 : 2.5))
		}
		buf[i] = x
	}
	return sound_from(buf)
}

load_audio :: proc() {
	music_bytes = build_music()
	music = rl.LoadMusicStreamFromMemory(".wav", raw_data(music_bytes), i32(len(music_bytes)))
	music.looping = true
	rl.SetMusicVolume(music, 0.55)
	rl.PlayMusicStream(music)

	snd_shoot = build_sfx(.Shoot)
	rl.SetSoundVolume(snd_shoot, 0.18)
	snd_hit = build_sfx(.Hit)
	rl.SetSoundVolume(snd_hit, 0.25)
	snd_explode[0] = build_sfx(.Explode)
	for i in 1 ..< len(snd_explode) do snd_explode[i] = rl.LoadSoundAlias(snd_explode[0])
	for s in snd_explode do rl.SetSoundVolume(s, 0.5)
	snd_big = build_sfx(.Big)
	snd_death = build_sfx(.Death)
	snd_warning = build_sfx(.Warning)
	snd_phase = build_sfx(.Phase)
	snd_win = build_sfx(.Win)
	rl.SetSoundVolume(snd_win, 0.7)
}

play_explode :: proc() {
	rl.PlaySound(snd_explode[explode_idx])
	explode_idx = (explode_idx + 1) % len(snd_explode)
}

// ---------------------------------------------------------------------------
// Game types
// ---------------------------------------------------------------------------

Enemy_Kind :: enum {
	Bat,
	Ghost,
	Pumpkin,
	Eye,
	Skull,
	Lantern,
}

// Each movement is a pure function of the enemy's age (except Dive, which
// locks onto the player when it starts its dash).
Move :: enum {
	Linear,    // origin + vel*t, plus sway p[0]*sin(t*p[1])
	Snake,     // x = ox + p0*sin(p1*t + p2), y = oy + p3*t
	Drop_Hold, // ease into (p0,p1), hover until p2, then fly up and away
	Ellipse,   // center (p0,p1), angle p2 + p3*t, radii (p4,p5), exit at p6
	Dive,      // ease into (p0,p1), at t=p2 dash at the player with speed p3
	Orbit,     // circle around a shared moving center; see orbit_center
}

Fire :: enum {
	None,
	Aimed,    // fan of fire_n bullets aimed at the player
	Ring,     // ring of fire_n bullets, alternating half-step rotation
	Spiral,   // fire_n arms rotating at fire_spin rad/s
	Fan_Down, // fan of fire_n bullets pointed straight down
}

Enemy :: struct {
	kind:                                                    Enemy_Kind,
	move:                                                    Move,
	fire:                                                    Fire,
	pos, origin, vel:                                        Vec2,
	age:                                                     f32,
	p:                                                       [8]f32,
	hp, score:                                               int,
	radius:                                                  f32,
	fire_delay, fire_interval, fire_speed, fire_spread, fire_spin: f32,
	fire_n, shots:                                           int,
	bullet_color:                                            rl.Color,
	state:                                                   int,
	flash:                                                   f32,
	dead:                                                    bool,
}

Bullet :: struct {
	pos, vel:          Vec2,
	radius:            f32,
	color:             rl.Color,
	curve, accel, age: f32,
}

Shot :: struct {
	pos: Vec2,
}

Particle :: struct {
	pos, vel:              Vec2,
	life, max_life, size:  f32,
	color:                 rl.Color,
	ring:                  bool,
}

Spawn :: struct {
	t: f32,
	e: Enemy,
}

Boss_State :: enum {
	Inactive,
	Enter,
	Fight,
	Transition,
	Dying,
	Dead,
}

Boss :: struct {
	state:              Boss_State,
	pos:                Vec2,
	hp, max_hp, phase:  int,
	t, prev_t, timer:   f32,
	flash:              f32,
	boom_t:             f32,
}

State :: enum {
	Title,
	Playing,
	Dead,
	Victory,
}

Game :: struct {
	state:        State,
	player:       Vec2,
	alive:        bool,
	fire_cd:      f32,
	death_timer:  f32,
	victory_timer: f32,
	shots:        [dynamic]Shot,
	bullets:      [dynamic]Bullet,
	enemies:      [dynamic]Enemy,
	particles:    [dynamic]Particle,
	spawns:       [dynamic]Spawn,
	spawn_idx:    int,
	wave:         int,
	wave_t:       f32,
	boss:         Boss,
	boss_started: bool,
	score:        int,
	hi_score:     int,
	kills:        int,
	time:         f32,
	anim_t:       f32,
	shake:        f32,
	flash_white:  f32,
	end_timer:    f32,
	ticks:        int,
	fx_rng:       Rng,
	new_hi:       bool,
}

g: Game

// Debug: `witch_shooter.exe -autotest` plays the level with an invincible
// auto-firing witch at high speed and logs wave timings to stdout.
autotest: bool

WAVE_NAMES := [8]string{"", "BAT SWARM", "PHANTOM SERPENTS", "PUMPKIN BASTION", "THE WATCHING RING", "SKULL RAIN", "WITCHFIRE CAROUSEL", "MALGRAVE, THE HEX LORD"}

// ---------------------------------------------------------------------------
// Wave scripting
// ---------------------------------------------------------------------------

new_enemy :: proc(kind: Enemy_Kind, move: Move, origin: Vec2) -> Enemy {
	e := Enemy {
		kind   = kind,
		move   = move,
		origin = origin,
		pos    = origin,
	}
	switch kind {
	case .Bat: e.hp, e.radius, e.score = 1, 16, 100
	case .Ghost: e.hp, e.radius, e.score = 2, 18, 150
	case .Pumpkin: e.hp, e.radius, e.score = 8, 22, 400
	case .Eye: e.hp, e.radius, e.score = 3, 18, 200
	case .Skull: e.hp, e.radius, e.score = 3, 18, 250
	case .Lantern: e.hp, e.radius, e.score = 30, 30, 1500
	}
	return e
}

set_fire :: proc(e: ^Enemy, f: Fire, n: int, delay, interval, speed: f32, color: rl.Color, spread: f32 = 0, spin: f32 = 0) {
	e.fire = f
	e.fire_n = n
	e.fire_delay = delay
	e.fire_interval = interval
	e.fire_speed = speed
	e.bullet_color = color
	e.fire_spread = spread
	e.fire_spin = spin
}

add_spawn :: proc(t: f32, e: Enemy) {
	append(&g.spawns, Spawn{t, e})
}

build_wave :: proc(n: int) {
	switch n {
	case 1:
		// Three gentle rows of bats drifting straight down. No bullets.
		for row in 0 ..< 3 {
			cnt := row % 2 == 0 ? 6 : 5
			x0: f32 = row % 2 == 0 ? 60 : 96
			for i in 0 ..< cnt {
				e := new_enemy(.Bat, .Linear, {x0 + f32(i) * 72, -30})
				e.vel = {0, 85}
				e.p[0], e.p[1] = 10, 3
				add_spawn(f32(row) * 1.7, e)
			}
		}

	case 2:
		// Ghost trains snaking down, taking aimed potshots.
		for i in 0 ..< 6 {
			e := new_enemy(.Ghost, .Snake, {150, -30})
			e.p = {100, 1.6, 0, 115, 0, 0, 0, 0}
			set_fire(&e, .Aimed, 1, 1.0, 1.8, 170, COL_PINK)
			add_spawn(f32(i) * 0.5, e)
		}
		for i in 0 ..< 6 {
			e := new_enemy(.Ghost, .Snake, {330, -30})
			e.p = {-100, 1.6, 0, 115, 0, 0, 0, 0}
			set_fire(&e, .Aimed, 1, 1.0, 1.8, 170, COL_PINK)
			add_spawn(3.5 + f32(i) * 0.5, e)
		}
		for i in 0 ..< 8 {
			left := i % 2 == 0
			e := new_enemy(.Ghost, .Snake, {left ? 110 : 370, -30})
			e.p = {left ? 70 : -70, 2.2, 0, 135, 0, 0, 0, 0}
			set_fire(&e, .Aimed, 1, 0.8, 1.5, 180, COL_PINK)
			add_spawn(7.5 + f32(i) * 0.4, e)
		}

	case 3:
		// Pumpkins drop into a V formation and pulse rings of fire while bats cross.
		targets := [5]Vec2{{240, 170}, {140, 130}, {340, 130}, {60, 90}, {420, 90}}
		for tp, i in targets {
			e := new_enemy(.Pumpkin, .Drop_Hold, {tp.x, -40})
			e.p[0], e.p[1], e.p[2] = tp.x, tp.y, 12
			set_fire(&e, .Ring, 10, 2.0, 2.2, 105, COL_ORANGE)
			add_spawn(f32(i) * 0.4, e)
		}
		for i in 0 ..< 5 {
			e := new_enemy(.Bat, .Linear, {-20, 40})
			e.vel = {160, 70}
			add_spawn(4.5 + f32(i) * 0.3, e)
		}
		for i in 0 ..< 5 {
			e := new_enemy(.Bat, .Linear, {W + 20, 40})
			e.vel = {-160, 70}
			add_spawn(7.5 + f32(i) * 0.3, e)
		}

	case 4:
		// Two trains of eyes circling on counter-rotating ellipses.
		for i in 0 ..< 9 {
			e := new_enemy(.Eye, .Ellipse, {240, -200})
			e.p = {240, 230, -PI / 2, 1.1, 170, 100, 11, 0}
			set_fire(&e, .Aimed, 1, 2.5, 3.0, 185, COL_CYAN)
			add_spawn(f32(i) * 0.32, e)
		}
		for i in 0 ..< 9 {
			e := new_enemy(.Eye, .Ellipse, {240, -200})
			e.p = {240, 270, -PI / 2, -1.15, 150, 120, 9, 0}
			set_fire(&e, .Fan_Down, 3, 2.0, 3.2, 150, COL_GREEN, 0.3)
			add_spawn(6 + f32(i) * 0.32, e)
		}

	case 5:
		// Skulls take position, shiver, then dive-bomb where you are.
		xs := [12]f32{80, 400, 160, 320, 240, 60, 420, 200, 280, 240, 120, 360}
		for x, i in xs {
			e := new_enemy(.Skull, .Dive, {x, -30})
			e.p[0], e.p[1], e.p[2], e.p[3] = x, 90 + f32(i % 3) * 35, 1.7, 430
			e.bullet_color = COL_RED
			add_spawn(f32(i) * 0.85, e)
		}
		flank := [4]struct {
			t:   f32,
			pos: Vec2,
			vx:  f32,
		}{{3, {-30, 70}, 95}, {7.5, {W + 30, 120}, -95}, {11, {-30, 160}, 110}, {11, {W + 30, 60}, -110}}
		for f in flank {
			e := new_enemy(.Ghost, .Linear, f.pos)
			e.vel = {f.vx, 0}
			set_fire(&e, .Fan_Down, 3, 0.8, 1.3, 150, COL_PURPLE, 0.35)
			add_spawn(f.t, e)
		}

	case 6:
		// Pumpkin lanterns carried by a ring of orbiting bats.
		carousel :: proc(t0, cx, swing, cy, spin: f32, ring: bool) {
			l := new_enemy(.Lantern, .Orbit, {cx, -90})
			l.p = {cx, swing, cy, 0, 0, 0, 16, 0}
			if ring {
				set_fire(&l, .Ring, 14, 3.2, 1.0, 115, COL_YELLOW)
			} else {
				set_fire(&l, .Spiral, 2, 3.2, 0.11, 125, COL_PINK, 0, spin)
			}
			add_spawn(t0, l)
			for k in 0 ..< 8 {
				b := new_enemy(.Bat, .Orbit, {cx, -90})
				b.hp = 2
				b.p = {cx, swing, cy, f32(k) * TAU / 8, spin > 0 ? 1.5 : -1.5, 78, 16, 0}
				add_spawn(t0, b)
			}
		}
		carousel(0, 240, 110, 190, 2.3, false)
		carousel(8, 240, -110, 150, -2.3, true)
	}
}

start_wave :: proc(n: int) {
	if autotest do fmt.printfln("t=%.2f start wave %d score=%d", g.time, n, g.score)
	g.wave = n
	clear(&g.spawns)
	g.spawn_idx = 0
	g.wave_t = -2.2 // banner time before the first spawn
	if n <= 6 {
		build_wave(n)
	} else {
		g.wave_t = -3.0
		g.boss = Boss {
			state  = .Inactive,
			hp     = 720,
			max_hp = 720,
			pos    = {240, -160},
		}
		g.boss_started = false
		rl.PlaySound(snd_warning)
	}
}

reset_game :: proc() {
	clear(&g.shots)
	clear(&g.bullets)
	clear(&g.enemies)
	clear(&g.particles)
	g.player = {240, 620}
	g.alive = true
	g.fire_cd = 0
	g.death_timer = 0
	g.victory_timer = 0
	g.score = 0
	g.kills = 0
	g.time = 0
	g.shake = 0
	g.flash_white = 0
	g.end_timer = 0
	g.ticks = 0
	g.new_hi = false
	g.fx_rng = Rng{777}
	g.boss = {}
	g.boss_started = false
	start_wave(1)
	rl.SeekMusicStream(music, 0)
	rl.SetMusicVolume(music, 0.55)
	g.state = .Playing
}

// ---------------------------------------------------------------------------
// Bullets & effects
// ---------------------------------------------------------------------------

spawn_bullet :: proc(pos: Vec2, ang, speed: f32, color: rl.Color, radius: f32 = 6, curve: f32 = 0, accel: f32 = 0) {
	append(&g.bullets, Bullet{pos = pos, vel = dir_of(ang) * speed, radius = radius, color = color, curve = curve, accel = accel})
}

fan :: proc(pos: Vec2, base: f32, n: int, spread, speed: f32, color: rl.Color, radius: f32 = 6) {
	for k in 0 ..< n {
		spawn_bullet(pos, base + (f32(k) - f32(n - 1) / 2) * spread, speed, color, radius)
	}
}

ring :: proc(pos: Vec2, n: int, offset, speed: f32, color: rl.Color, radius: f32 = 6, curve: f32 = 0, accel: f32 = 0) {
	for k in 0 ..< n {
		spawn_bullet(pos, offset + f32(k) * TAU / f32(n), speed, color, radius, curve, accel)
	}
}

frand :: proc() -> f32 {return rng_next(&g.fx_rng)}

explode :: proc(pos: Vec2, color: rl.Color, n: int, speed: f32, size: f32 = 4) {
	for _ in 0 ..< n {
		a := frand() * PI
		s := speed * (0.3 + 0.7 * abs(frand()))
		life := 0.35 + 0.35 * abs(frand())
		append(&g.particles, Particle{pos = pos, vel = dir_of(a) * s, life = life, max_life = life, size = size * (0.6 + 0.6 * abs(frand())), color = color})
	}
	append(&g.particles, Particle{pos = pos, life = 0.35, max_life = 0.35, size = speed * 0.25, color = color, ring = true})
}

clear_bullets_to_score :: proc() {
	for b in g.bullets {
		append(&g.particles, Particle{pos = b.pos, vel = {0, -60}, life = 0.6, max_life = 0.6, size = 3, color = COL_YELLOW})
		g.score += 10
	}
	clear(&g.bullets)
}

on_screen :: proc(p: Vec2, margin: f32 = 0) -> bool {
	return p.x > -margin && p.x < W + margin && p.y > -margin && p.y < H + margin
}

// ---------------------------------------------------------------------------
// Enemies
// ---------------------------------------------------------------------------

orbit_center :: proc(e: ^Enemy, t: f32) -> Vec2 {
	x := e.p[0] + e.p[1] * math.sin(max(0, t - 3) * 0.55)
	y := -90 + smoothstep(0, 3, t) * (e.p[2] + 90) - smoothstep(e.p[6], e.p[6] + 3, t) * 600
	return {x, y}
}

enemy_fire :: proc(e: ^Enemy) {
	// Enemies never fire from off-screen or from the bottom third of the screen.
	if !on_screen(e.pos, -8) || e.pos.y > H * 0.62 do return
	col := e.bullet_color
	switch e.fire {
	case .None:
	case .Aimed:
		fan(e.pos, angle_to(e.pos, g.player), e.fire_n, e.fire_spread, e.fire_speed, col)
	case .Fan_Down:
		fan(e.pos, PI / 2, e.fire_n, e.fire_spread, e.fire_speed, col)
	case .Ring:
		ring(e.pos, e.fire_n, f32(e.shots % 2) * PI / f32(e.fire_n), e.fire_speed, col)
	case .Spiral:
		ring(e.pos, e.fire_n, e.age * e.fire_spin, e.fire_speed, col)
	}
}

update_enemy :: proc(e: ^Enemy) {
	e.age += DT
	e.flash = max(0, e.flash - DT)
	t := e.age
	switch e.move {
	case .Linear:
		e.pos = e.origin + e.vel * t
		e.pos.x += e.p[0] * math.sin(t * e.p[1])
	case .Snake:
		e.pos.x = e.origin.x + e.p[0] * math.sin(e.p[1] * t + e.p[2])
		e.pos.y = e.origin.y + e.p[3] * t
	case .Drop_Hold:
		target := Vec2{e.p[0], e.p[1]}
		sway := Vec2{6 * math.sin(t * 1.7), 4 * math.sin(t * 2.3)} * smoothstep(1.2, 2.2, t)
		if t < 1.5 {
			e.pos = lerp_v(e.origin, target, ease_out(t / 1.5)) + sway
		} else if t < e.p[2] {
			e.pos = target + sway
		} else {
			d := t - e.p[2]
			e.pos = target + sway + {0, -d * d * 90}
		}
	case .Ellipse:
		th := e.p[2] + e.p[3] * t
		e.pos = {e.p[0] + e.p[4] * math.cos(th), e.p[1] + e.p[5] * math.sin(th)}
		e.pos.y += -320 * (1 - smoothstep(0, 2, t)) - 600 * smoothstep(e.p[6], e.p[6] + 2.5, t)
	case .Dive:
		if e.state == 0 {
			e.pos = lerp_v(e.origin, {e.p[0], e.p[1]}, ease_out(t / 0.8))
			if t >= e.p[2] {
				e.state = 1
				a := angle_to(e.pos, g.player)
				e.vel = dir_of(a) * e.p[3]
				if on_screen(e.pos) do fan(e.pos, a, 3, 0.4, 140, e.bullet_color)
			}
		} else {
			e.pos += e.vel * DT
		}
	case .Orbit:
		c := orbit_center(e, t)
		r := e.p[5]
		if r > 0 do r += 18 * math.sin(t * 1.6)
		ang := e.p[3] + e.p[4] * t
		e.pos = c + Vec2{math.cos(ang), math.sin(ang)} * r
	}

	if e.fire != .None {
		for {
			next := e.fire_delay + f32(e.shots) * e.fire_interval
			if e.age < next do break
			e.shots += 1
			enemy_fire(e)
		}
	}

	// Leave the play field.
	if e.age > 2.5 && !on_screen(e.pos, 110) do e.dead = true
}

damage_enemy :: proc(e: ^Enemy) {
	e.hp -= 1
	e.flash = 0.06
	if e.hp <= 0 {
		e.dead = true
		g.score += e.score
		g.kills += 1
		col := COL_PURPLE
		switch e.kind {
		case .Bat: col = COL_PURPLE
		case .Ghost: col = COL_WHITE
		case .Pumpkin, .Lantern: col = COL_ORANGE
		case .Eye: col = COL_CYAN
		case .Skull: col = COL_RED
		}
		big := e.kind == .Lantern || e.kind == .Pumpkin
		explode(e.pos, col, big ? 30 : 16, big ? 260 : 180, big ? 5 : 4)
		if big do g.shake = max(g.shake, 6)
		play_explode()
	} else {
		rl.PlaySound(snd_hit)
	}
}

// ---------------------------------------------------------------------------
// Boss
// ---------------------------------------------------------------------------

// Returns (index, true) when a periodic event with the given interval/offset
// happens between prev and cur.
tick :: proc(prev, cur, interval, offset: f32) -> (int, bool) {
	if cur < offset do return 0, false
	b := int(math.floor((cur - offset) / interval))
	a := prev < offset ? -1 : int(math.floor((prev - offset) / interval))
	return b, b > a
}

boss_mouth :: proc() -> Vec2 {return g.boss.pos + {0, 36}}

boss_pattern :: proc(b: ^Boss) {
	t, pt := b.t, b.prev_t
	target: Vec2
	switch b.phase {
	case 1:
		// Sweeping side to side: rotating rings and aimed fans.
		target = {240 + 130 * math.sin(t * 0.7), 140 + 16 * math.sin(t * 1.3)}
		if i, ok := tick(pt, t, 0.85, 0.3); ok {
			ring(boss_mouth(), 18, f32(i) * 0.17, 130, COL_PURPLE, 7)
		}
		if _, ok := tick(pt, t, 1.7, 1.0); ok {
			fan(boss_mouth(), angle_to(boss_mouth(), g.player), 5, 0.2, 215, COL_RED)
		}
	case 2:
		// Centered: curving spiral galaxy plus aimed hex bolts.
		target = {240 + 70 * math.sin(t * 0.5), 165}
		if i, ok := tick(pt, t, 0.16, 0.5); ok {
			ring(boss_mouth(), 3, t * 1.7, 115, COL_PINK, 6, 0.4)
			if i % 2 == 0 do ring(boss_mouth(), 3, -t * 1.7 + PI / 3, 115, COL_CYAN, 6, -0.4)
		}
		if _, ok := tick(pt, t, 2.4, 1.5); ok {
			a := angle_to(boss_mouth(), g.player)
			for s in ([3]f32{190, 230, 270}) do spawn_bullet(boss_mouth(), a, s, COL_YELLOW, 8)
		}
	case 3:
		// Enraged: fast weave, counter-rotating spirals, fans and accelerating rings.
		target = {240 + 150 * math.sin(t * 1.05), 165 + 25 * math.sin(t * 2.1)}
		if _, ok := tick(pt, t, 0.18, 0.6); ok {
			ring(boss_mouth(), 3, t * 2.2, 105, COL_RED, 6)
			ring(boss_mouth(), 3, -t * 2.2 + PI / 3, 105, COL_ORANGE, 6)
		}
		if _, ok := tick(pt, t, 2.8, 1.2); ok {
			fan(boss_mouth(), angle_to(boss_mouth(), g.player), 7, 0.16, 175, COL_WHITE)
		}
		if i, ok := tick(pt, t, 5.0, 3.0); ok {
			ring(boss_mouth(), 24, f32(i) * 0.13, 40, COL_GREEN, 6, 0, 70)
		}
		g.shake = max(g.shake, 1.2)
	}
	b.pos = lerp_v(b.pos, target, 1 - math.exp(-DT * 4))
}

update_boss :: proc() {
	b := &g.boss
	b.flash = max(0, b.flash - DT)
	switch b.state {
	case .Inactive, .Dead:
	case .Enter:
		b.timer += DT
		b.pos = {240, lerp_f(-160, 150, ease_out(b.timer / 3))}
		if b.timer >= 3.2 {
			b.state = .Fight
			b.phase = 1
			b.t, b.prev_t = 0, 0
		}
	case .Fight:
		b.prev_t = b.t
		b.t += DT
		boss_pattern(b)
		frac := f32(b.hp) / f32(b.max_hp)
		if (b.phase == 1 && frac <= 0.66) || (b.phase == 2 && frac <= 0.33) {
			b.state = .Transition
			b.timer = 0
			clear_bullets_to_score()
			rl.PlaySound(snd_phase)
			g.shake = 10
			g.flash_white = 0.6
		}
	case .Transition:
		b.timer += DT
		b.flash = 0.05 if int(b.timer * 12) % 2 == 0 else 0
		b.pos = lerp_v(b.pos, {240, 150}, 1 - math.exp(-DT * 3))
		if b.timer >= 1.8 {
			b.phase += 1
			b.state = .Fight
			b.t, b.prev_t = 0, 0
		}
	case .Dying:
		b.timer += DT
		b.boom_t += DT
		g.shake = max(g.shake, 5)
		if b.boom_t >= 0.12 {
			b.boom_t = 0
			off := Vec2{frand() * 60, frand() * 50}
			explode(b.pos + off, b.timer < 1.5 ? COL_PURPLE : COL_ORANGE, 14, 200)
			play_explode()
		}
		if b.timer >= 3 {
			b.state = .Dead
			explode(b.pos, COL_YELLOW, 80, 420, 6)
			explode(b.pos, COL_PURPLE, 60, 300, 5)
			rl.PlaySound(snd_big)
			g.shake = 16
			g.flash_white = 1
			g.victory_timer = 2.5
		}
	}
}

boss_hittable :: proc() -> bool {return g.boss.state == .Fight}

boss_body_contains :: proc(p: Vec2, rx, ry: f32) -> bool {
	d := p - g.boss.pos
	return abs(d.x) < rx && abs(d.y) < ry
}

damage_boss :: proc() {
	b := &g.boss
	b.hp -= 1
	b.flash = 0.04
	g.score += 10
	if g.ticks % 4 == 0 do rl.PlaySound(snd_hit)
	if b.hp <= 0 {
		b.hp = 0
		b.state = .Dying
		b.timer = 0
		clear_bullets_to_score()
		for &e in g.enemies {
			explode(e.pos, COL_PURPLE, 10, 150)
			e.dead = true
		}
		g.score += 20000
		rl.PlaySound(snd_big)
	}
}

// ---------------------------------------------------------------------------
// Player
// ---------------------------------------------------------------------------

kill_player :: proc() {
	if !g.alive || autotest do return
	g.alive = false
	g.death_timer = 1.8
	explode(g.player, COL_PINK, 40, 300, 5)
	explode(g.player, COL_YELLOW, 25, 180, 4)
	rl.PlaySound(snd_death)
	g.shake = 12
	rl.SetMusicVolume(music, 0.2)
}

update_player :: proc() {
	dir := Vec2{}
	if rl.IsKeyDown(.LEFT) do dir.x -= 1
	if rl.IsKeyDown(.RIGHT) do dir.x += 1
	if rl.IsKeyDown(.UP) do dir.y -= 1
	if rl.IsKeyDown(.DOWN) do dir.y += 1
	if autotest {
		tx: f32 = 240
		if g.boss.state == .Fight do tx = g.boss.pos.x
		else if len(g.enemies) > 0 do tx = g.enemies[0].pos.x
		dir = {clamp((tx - g.player.x) / 20, -1, 1), 0}
	}
	if dir.x != 0 && dir.y != 0 do dir *= 0.7071
	g.player += dir * PLAYER_SPEED * DT
	g.player.x = clamp(g.player.x, 18, W - 18)
	g.player.y = clamp(g.player.y, 30, H - 24)

	g.fire_cd -= DT
	if (rl.IsKeyDown(.Z) || autotest) && g.fire_cd <= 0 {
		g.fire_cd = SHOT_COOLDOWN
		append(&g.shots, Shot{g.player + {-9, -18}})
		append(&g.shots, Shot{g.player + {9, -18}})
		rl.PlaySound(snd_shoot)
	}

	// Sparkly broom trail.
	if g.ticks % 3 == 0 {
		append(&g.particles, Particle{pos = g.player + {20 + frand() * 3, 14}, vel = {frand() * 20, 70}, life = 0.4, max_life = 0.4, size = 2.5, color = frand() > 0 ? COL_YELLOW : COL_ORANGE})
	}
}

// ---------------------------------------------------------------------------
// Simulation step
// ---------------------------------------------------------------------------

update_particles :: proc() {
	for i := len(g.particles) - 1; i >= 0; i -= 1 {
		p := &g.particles[i]
		p.life -= DT
		p.pos += p.vel * DT
		p.vel *= 0.96
		if p.life <= 0 do unordered_remove(&g.particles, i)
	}
}

update_bullets :: proc() {
	for i := len(g.bullets) - 1; i >= 0; i -= 1 {
		b := &g.bullets[i]
		b.age += DT
		if b.curve != 0 {
			c, s := math.cos(b.curve * DT), math.sin(b.curve * DT)
			b.vel = {b.vel.x * c - b.vel.y * s, b.vel.x * s + b.vel.y * c}
		}
		if b.accel != 0 {
			sp := vlen(b.vel)
			b.vel *= (sp + b.accel * DT) / sp
		}
		b.pos += b.vel * DT
		if !on_screen(b.pos, 30) do unordered_remove(&g.bullets, i)
	}
}

update_game :: proc() {
	g.ticks += 1
	g.time += DT

	if g.alive {
		update_player()
	} else {
		g.death_timer -= DT
		if g.death_timer <= 0 {
			g.state = .Dead
			g.end_timer = 0
			if g.score > g.hi_score {
				g.hi_score = g.score
				g.new_hi = true
			}
		}
	}

	// Spawning.
	g.wave_t += DT
	for g.spawn_idx < len(g.spawns) && g.wave_t >= g.spawns[g.spawn_idx].t {
		append(&g.enemies, g.spawns[g.spawn_idx].e)
		g.spawn_idx += 1
	}
	if g.wave == 7 && !g.boss_started && g.wave_t >= 0 {
		g.boss_started = true
		g.boss.state = .Enter
		g.boss.timer = 0
	}

	// Player shots.
	for i := len(g.shots) - 1; i >= 0; i -= 1 {
		s := &g.shots[i]
		s.pos.y -= SHOT_SPEED * DT
		hit := s.pos.y < -20
		if !hit {
			for &e in g.enemies {
				if e.dead || e.pos.y < -10 do continue
				if vlen(e.pos - s.pos) < e.radius + 5 {
					damage_enemy(&e)
					hit = true
					break
				}
			}
		}
		if !hit && boss_hittable() && boss_body_contains(s.pos, 54, 50) {
			damage_boss()
			append(&g.particles, Particle{pos = s.pos, vel = {0, -40}, life = 0.15, max_life = 0.15, size = 5, color = COL_CYAN})
			hit = true
		}
		if hit do unordered_remove(&g.shots, i)
	}

	for &e in g.enemies do if !e.dead do update_enemy(&e)
	update_boss()
	update_bullets()
	update_particles()

	// Collisions with the player.
	if g.alive {
		for b in g.bullets {
			if vlen(b.pos - g.player) < b.radius * 0.75 + PLAYER_R {
				kill_player()
				break
			}
		}
		for e in g.enemies {
			if !e.dead && vlen(e.pos - g.player) < e.radius * 0.65 + PLAYER_R {
				kill_player()
				break
			}
		}
		bs := g.boss.state
		if (bs == .Fight || bs == .Transition || bs == .Enter) && boss_body_contains(g.player, 44, 44) {
			kill_player()
		}
	}

	for i := len(g.enemies) - 1; i >= 0; i -= 1 {
		if g.enemies[i].dead do ordered_remove(&g.enemies, i)
	}

	// Wave progression.
	if g.alive && g.wave >= 1 && g.wave <= 6 && g.spawn_idx >= len(g.spawns) && len(g.enemies) == 0 {
		start_wave(g.wave + 1)
	}

	if g.victory_timer > 0 && g.alive {
		g.victory_timer -= DT
		if g.victory_timer <= 0 {
			g.state = .Victory
			g.end_timer = 0
			if g.score > g.hi_score {
				g.hi_score = g.score
				g.new_hi = true
			}
			rl.SetMusicVolume(music, 0.25)
			rl.PlaySound(snd_win)
		}
	}
}

// Keeps the world gently moving behind title and end cards.
update_ambient :: proc() {
	g.ticks += 1
	update_bullets()
	update_particles()
}

// ---------------------------------------------------------------------------
// Drawing
// ---------------------------------------------------------------------------

hash_u32 :: proc(x: u32) -> u32 {
	h := x * 2654435761
	h ~= h >> 15
	h *= 2246822519
	h ~= h >> 13
	return h
}

draw_background :: proc(t: f32) {
	rl.DrawRectangleGradientV(0, 0, W, H, {8, 6, 26, 255}, {34, 14, 48, 255})

	// Stars in three parallax layers.
	for i in 0 ..< 110 {
		h := hash_u32(u32(i) + 1)
		layer := int(h % 3)
		speeds := [3]f32{12, 30, 60}
		speed := speeds[layer]
		x := f32(h % W)
		y := math.mod(f32((h >> 10) % H) + t * speed, f32(H))
		tw := 0.5 + 0.5 * math.sin(t * 3 + f32(h % 100))
		sizes := [3]f32{1, 1.5, 2}
		size := sizes[layer]
		rl.DrawCircleV({x, y}, size, with_alpha(COL_WHITE, 0.3 + 0.5 * tw * f32(layer + 1) / 3))
	}

	// Moon.
	mp := Vec2{372, 118}
	rl.DrawCircleV(mp, 70, {255, 240, 200, 14})
	rl.DrawCircleV(mp, 56, {255, 240, 200, 22})
	rl.DrawCircleV(mp, 44, {238, 230, 200, 255})
	rl.DrawCircleV(mp + {-14, -10}, 9, {210, 200, 175, 255})
	rl.DrawCircleV(mp + {12, 14}, 6, {210, 200, 175, 255})
	rl.DrawCircleV(mp + {16, -16}, 4, {210, 200, 175, 255})

	// Drifting cloud silhouettes.
	for i in 0 ..< 5 {
		h := hash_u32(u32(i) + 999)
		x := f32(h % W)
		y := math.mod(f32((h >> 8) % H) + t * 22, f32(H + 160)) - 80
		c := rl.Color{48, 24, 70, 150}
		rl.DrawEllipse(i32(x), i32(y), 70, 18, c)
		rl.DrawEllipse(i32(x + 40), i32(y - 10), 46, 16, c)
		rl.DrawEllipse(i32(x - 44), i32(y + 4), 40, 12, c)
	}

	// Enraged boss tints the sky.
	if g.boss.state == .Fight && g.boss.phase == 3 {
		a := 0.12 + 0.08 * math.sin(t * 6)
		rl.DrawRectangle(0, 0, W, H, with_alpha({200, 20, 40, 255}, a))
	}
}

draw_enemy :: proc(e: ^Enemy) {
	spr: Sprite
	scale: f32 = 3
	sx, sy: f32 = 1, 1
	off := Vec2{}
	tint := rl.WHITE
	rot: f32 = 0
	switch e.kind {
	case .Bat:
		spr = spr_bat
		sy = 1 + 0.35 * math.sin(e.age * 16)
	case .Ghost:
		spr = spr_ghost
		tint.a = u8(200 + 55 * math.sin(e.age * 5))
		off.y = 3 * math.sin(e.age * 4)
	case .Pumpkin:
		spr = spr_pumpkin
		rot = 8 * math.sin(e.age * 2)
	case .Eye:
		spr = spr_eye
		sx = 1 + 0.08 * math.sin(e.age * 6)
	case .Skull:
		spr = spr_skull
		if e.state == 0 && e.age > 1.0 {
			off.x = math.sin(e.age * 70) * 2.5
			tint = int(e.age * 14) % 2 == 0 ? rl.Color{255, 140, 140, 255} : rl.WHITE
			// Telegraph the dive with a faint line.
			if e.age > 1.15 do rl.DrawLineEx(e.pos, g.player, 1.5, with_alpha(COL_RED, 0.25))
		} else if e.state == 1 {
			for k in 1 ..= 3 {
				p := e.pos - e.vel * (0.025 * f32(k))
				rl.DrawCircleV(p, 12 - f32(k) * 3, with_alpha(COL_RED, 0.35 - f32(k) * 0.08))
			}
		}
	case .Lantern:
		spr = spr_pumpkin
		scale = 4.5
		rot = 6 * math.sin(e.age * 1.5)
		glow := 0.25 + 0.1 * math.sin(e.age * 8)
		rl.DrawCircleV(e.pos, 56, with_alpha(COL_ORANGE, glow * 0.5))
		rl.DrawCircleV(e.pos, 42, with_alpha(COL_YELLOW, glow * 0.5))
	}
	draw_sprite(spr, e.pos + off, scale, e.flash > 0, tint, rot, sx, sy)
}

draw_boss :: proc() {
	b := &g.boss
	if b.state == .Inactive || b.state == .Dead do return
	t := g.time
	pos := b.pos
	if b.state == .Dying do pos += {math.sin(t * 90) * 4, math.cos(t * 77) * 3}

	// Aura.
	aura := b.phase == 3 ? COL_RED : COL_PURPLE
	pulse := 0.5 + 0.5 * math.sin(t * 4)
	rl.DrawCircleV(pos, 92 + pulse * 8, with_alpha(aura, 0.10))
	rl.DrawCircleV(pos, 74 + pulse * 5, with_alpha(aura, 0.14))

	// Orbiting hex orbs.
	for k in 0 ..< 4 {
		a := t * (b.phase == 3 ? 3.0 : 1.6) + f32(k) * TAU / 4
		op := pos + Vec2{math.cos(a) * 86, math.sin(a) * 30 + 10}
		rl.DrawCircleV(op, 9, with_alpha(aura, 0.4))
		rl.DrawCircleV(op, 5, COL_WHITE)
	}

	tint := rl.WHITE
	if b.state == .Dying do tint = int(t * 20) % 2 == 0 ? rl.Color{255, 180, 120, 255} : rl.WHITE
	draw_sprite(spr_boss, pos + {0, math.sin(t * 2) * 3}, 4, b.flash > 0, tint)
}

draw_bullets :: proc() {
	for b in g.bullets {
		rl.DrawCircleV(b.pos, b.radius * 1.6, with_alpha(b.color, 0.25))
		rl.DrawCircleV(b.pos, b.radius, b.color)
		rl.DrawCircleV(b.pos, b.radius * 0.5, COL_WHITE)
	}
}

draw_player :: proc() {
	if !g.alive do return
	bob := math.sin(g.time * 6) * 1.5
	draw_sprite(spr_witch, g.player + {0, bob}, 3)
	// Visible hitbox.
	rl.DrawCircleV(g.player, PLAYER_R + 2, with_alpha(COL_PINK, 0.8))
	rl.DrawCircleV(g.player, PLAYER_R, COL_WHITE)
}

draw_particles :: proc() {
	for p in g.particles {
		k := p.life / p.max_life
		if p.ring {
			r := p.size * (1.6 - k)
			rl.DrawCircleLinesV(p.pos, r, with_alpha(p.color, k))
			rl.DrawCircleLinesV(p.pos, r + 1, with_alpha(p.color, k * 0.6))
		} else {
			rl.DrawCircleV(p.pos, p.size * (0.4 + 0.6 * k), with_alpha(p.color, k))
		}
	}
}

text_center :: proc(text: cstring, y: f32, size: i32, color: rl.Color) {
	w := rl.MeasureText(text, size)
	x := (W - w) / 2
	rl.DrawText(text, x + 2, i32(y) + 2, size, {0, 0, 0, color.a})
	rl.DrawText(text, x, i32(y), size, color)
}

draw_hud :: proc() {
	rl.DrawText(fmt.ctprintf("SCORE %07d", g.score), 12, 10, 20, COL_WHITE)
	hi := fmt.ctprintf("HI %07d", max(g.hi_score, g.score))
	rl.DrawText(hi, W - 12 - rl.MeasureText(hi, 20), 10, 20, COL_YELLOW)
	label := g.wave <= 6 ? fmt.ctprintf("WAVE %d/6", g.wave) : cstring("BOSS")
	rl.DrawText(label, 12, H - 26, 18, with_alpha(COL_WHITE, 0.7))

	b := &g.boss
	if b.state == .Enter || b.state == .Fight || b.state == .Transition || b.state == .Dying {
		x, y, w, h: f32 = 40, 42, W - 80, 12
		frac := f32(b.hp) / f32(b.max_hp)
		if b.state == .Enter do frac *= ease_out(b.timer / 3)
		rl.DrawRectangleRec({x - 2, y - 2, w + 4, h + 4}, {0, 0, 0, 180})
		rl.DrawRectangleRec({x, y, w * frac, h}, b.phase == 3 ? COL_RED : COL_PURPLE)
		for k in 1 ..< 3 do rl.DrawRectangleRec({x + w * f32(k) / 3 - 1, y, 2, h}, {0, 0, 0, 200})
		rl.DrawText("MALGRAVE", i32(x), i32(y + h + 4), 14, with_alpha(COL_WHITE, 0.8))
	}
}

draw_banner :: proc() {
	if g.wave_t >= 0 || !g.alive do return
	if g.wave <= 6 {
		total: f32 = 2.2
		el := total + g.wave_t
		a := min(1, el * 3) * min(1, -g.wave_t * 3)
		text_center(fmt.ctprintf("WAVE %d", g.wave), 280, 48, with_alpha(COL_YELLOW, a))
		text_center(fmt.ctprintf("%s", WAVE_NAMES[g.wave]), 338, 22, with_alpha(COL_WHITE, a))
	} else {
		a: f32 = int(g.wave_t * 6) % 2 == 0 ? 1 : 0.35
		rl.DrawRectangle(0, 270, W, 110, with_alpha({120, 0, 20, 255}, 0.45))
		text_center("WARNING!", 285, 52, with_alpha(COL_RED, a))
		text_center(fmt.ctprintf("%s", WAVE_NAMES[7]), 345, 22, COL_WHITE)
	}
}

draw_title :: proc() {
	rl.DrawRectangle(0, 0, W, H, {0, 0, 0, 90})
	text_center("WITCH", 150, 72, COL_PURPLE)
	text_center("SHOOTER", 222, 72, COL_YELLOW)
	draw_sprite(spr_witch, {240, 380 + math.sin(g.anim_t * 3) * 8}, 6)
	text_center("ARROW KEYS  -  move", 480, 20, COL_WHITE)
	text_center("Z  -  shoot", 508, 20, COL_WHITE)
	text_center("One hit and you're hexed.", 548, 18, with_alpha(COL_PINK, 0.9))
	if int(g.anim_t * 2) % 2 == 0 do text_center("PRESS Z TO START", 610, 26, COL_YELLOW)
}

draw_end_card :: proc(victory: bool) {
	a := min(1, g.end_timer * 2)
	rl.DrawRectangle(0, 0, W, H, with_alpha({0, 0, 0, 255}, 0.55 * a))
	panel := rl.Rectangle{50, 190, W - 100, 330}
	rl.DrawRectangleRounded(panel, 0.08, 8, with_alpha({28, 14, 44, 255}, 0.95 * a))
	rl.DrawRectangleRoundedLinesEx(panel, 0.08, 8, 3, with_alpha(victory ? COL_YELLOW : COL_PINK, a))

	if victory {
		text_center("VICTORY!", 215, 50, with_alpha(COL_YELLOW, a))
		text_center("The Hex Lord is vanquished.", 272, 18, with_alpha(COL_WHITE, a))
	} else {
		text_center("YOU WERE HEXED", 215, 38, with_alpha(COL_PINK, a))
		reached := g.wave <= 6 ? fmt.ctprintf("Fell on wave %d: %s", g.wave, WAVE_NAMES[g.wave]) : cstring("Fell to Malgrave, the Hex Lord")
		text_center(reached, 268, 18, with_alpha(COL_WHITE, a))
	}
	text_center(fmt.ctprintf("SCORE  %d", g.score), 320, 32, with_alpha(COL_WHITE, a))
	text_center(fmt.ctprintf("BEST   %d", g.hi_score), 362, 22, with_alpha(COL_YELLOW, a))
	if g.new_hi do text_center("NEW HIGH SCORE!", 394, 18, with_alpha(COL_CYAN, a))
	text_center(fmt.ctprintf("Enemies defeated: %d", g.kills), 422, 18, with_alpha(COL_WHITE, a * 0.8))
	if g.end_timer > 1.0 && int(g.anim_t * 2) % 2 == 0 {
		text_center("Press Z or ENTER to restart", 470, 20, COL_YELLOW)
	}
}

draw_world :: proc() {
	draw_background(g.anim_t)
	if g.state == .Title {
		draw_title()
		return
	}
	for &e in g.enemies do draw_enemy(&e)
	draw_boss()
	for s in g.shots do draw_sprite(spr_bolt, s.pos, 3)
	draw_player()
	draw_bullets()
	draw_particles()
}

// ---------------------------------------------------------------------------
// Main
// ---------------------------------------------------------------------------

main :: proc() {
	rl.SetConfigFlags({.WINDOW_RESIZABLE, .VSYNC_HINT})
	rl.InitWindow(W, H, "Witch Shooter")
	defer rl.CloseWindow()

	// Shrink the window on small displays.
	mh := rl.GetMonitorHeight(rl.GetCurrentMonitor())
	if mh > 0 && mh < H + 120 {
		h := mh - 120
		rl.SetWindowSize(i32(f32(h) * W / H), h)
	}
	rl.SetTargetFPS(60)
	rl.SetExitKey(.ESCAPE)

	rl.InitAudioDevice()
	defer rl.CloseAudioDevice()

	load_sprites()
	load_audio()

	target := rl.LoadRenderTexture(W, H)
	rl.SetTextureFilter(target.texture, .BILINEAR)

	g.state = .Title
	g.fx_rng = Rng{777}
	shots_dir := ""
	for a, i in os.args {
		if a == "-autotest" do autotest = true
		if a == "-shots" && i + 1 < len(os.args) do shots_dir = os.args[i + 1]
	}
	if autotest {
		reset_game()
		max_bullets := 0
		for g.state == .Playing && g.time < 600 {
			update_game()
			max_bullets = max(max_bullets, len(g.bullets))
			if shots_dir != "" && g.ticks % 300 == 0 {
				g.anim_t = g.time
				rl.BeginTextureMode(target)
				draw_world()
				draw_hud()
				draw_banner()
				rl.EndTextureMode()
				img := rl.LoadImageFromTexture(target.texture)
				rl.ImageFlipVertical(&img)
				rl.ExportImage(img, fmt.ctprintf("%s/shot_%04d.png", shots_dir, g.ticks / 60))
				rl.UnloadImage(img)
				free_all(context.temp_allocator)
			}
			if g.ticks % 600 == 0 do fmt.printfln("t=%.0f wave=%d enemies=%d bullets=%d boss=%v hp=%d", g.time, g.wave, len(g.enemies), len(g.bullets), g.boss.state, g.boss.hp)
		}
		fmt.printfln("END state=%v t=%.2f score=%d kills=%d max_bullets=%d", g.state, g.time, g.score, g.kills, max_bullets)
		return
	}
	acc: f32 = 0

	for !rl.WindowShouldClose() {
		rl.UpdateMusicStream(music)
		frame_dt := min(rl.GetFrameTime(), 0.1)
		g.anim_t += frame_dt

		start_pressed := rl.IsKeyPressed(.Z) || rl.IsKeyPressed(.ENTER) || rl.IsKeyPressed(.R)
		switch g.state {
		case .Title:
			if start_pressed {
				reset_game()
				acc = 0
			}
		case .Dead, .Victory:
			g.end_timer += frame_dt
			if g.end_timer > 1.0 && start_pressed {
				reset_game()
				acc = 0
			}
		case .Playing:
		}

		// Fixed timestep keeps every run identical.
		acc += frame_dt
		for acc >= DT {
			acc -= DT
			if g.state == .Playing do update_game()
			else do update_ambient()
			g.shake = max(0, g.shake - DT * 20)
			g.flash_white = max(0, g.flash_white - DT * 2)
		}

		// Render the game at its logical resolution.
		rl.BeginTextureMode(target)
		rl.ClearBackground(rl.BLACK)
		cam := rl.Camera2D {
			zoom   = 1,
			offset = {math.sin(g.anim_t * 83) * g.shake * 0.5, math.cos(g.anim_t * 71) * g.shake * 0.5},
		}
		rl.BeginMode2D(cam)
		draw_world()
		rl.EndMode2D()
		if g.flash_white > 0 do rl.DrawRectangle(0, 0, W, H, with_alpha(COL_WHITE, g.flash_white * 0.6))
		if g.state != .Title do draw_hud()
		if g.state == .Playing do draw_banner()
		if g.state == .Dead do draw_end_card(false)
		if g.state == .Victory do draw_end_card(true)
		rl.EndTextureMode()

		// Letterbox to the window.
		sw, sh := f32(rl.GetScreenWidth()), f32(rl.GetScreenHeight())
		scale := min(sw / W, sh / H)
		dw, dh := W * scale, H * scale
		rl.BeginDrawing()
		rl.ClearBackground(rl.BLACK)
		rl.DrawTexturePro(target.texture, {0, 0, W, -H}, {(sw - dw) / 2, (sh - dh) / 2, dw, dh}, {0, 0}, 0, rl.WHITE)
		rl.EndDrawing()

		free_all(context.temp_allocator)
	}
}
