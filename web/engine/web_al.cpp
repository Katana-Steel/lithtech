// The OpenAL subset that runtime/sound/src/sys/openal/openal.cpp uses, for the browser build.
// The engine runs in a Worker, which has no AudioContext. The state and every read-back stay here;
// the commands of one frame go to the page in one message (web_al_flush), where Web Audio plays them
// (web/run/browser/audio.mjs). The page reports the end of a sound through a SharedArrayBuffer.
#include <AL/al.h>
#include <AL/alc.h>
#include <emscripten.h>

#include <algorithm>
#include <cfloat>
#include <cstdio>
#include <deque>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "web_al.h"

namespace {

// Keep in step with OP in web/run/browser/audio.mjs.
enum Op {
	kPlay = 1,
	kStop = 2,
	kGain = 3,
	kLoop = 4,
	kPosition = 5,
	kReferenceDistance = 6,
	kMaxDistance = 7,
	kListenerPosition = 8,
	kListenerOrientation = 9,
	kDeleteSource = 10,
	kDeleteBuffer = 11,
	kPitch = 12,
	kQueue = 13,
	kPlayQueue = 14,
};

// The page keeps one "ended" slot per source id.
constexpr ALuint kMaxSources = 1024;

struct Buffer {
	ALsizei size = 0;
	ALsizei frequency = 0;
	int channels = 0;
	int bits = 0;
};

// A buffer in the stream of a source (alSourceQueueBuffers). The serial is unique for the run, so
// the "processed" value that the page writes cannot match a buffer of an older source with the same id.
struct Queued {
	ALuint buffer;
	int serial;
};

struct Source {
	ALuint buffer = 0;
	std::deque<Queued> queue;
	int stoppedSerial = 0;
	double queueClockMs = 0;
	int queueClockProcessed = 0;
	bool relative = false;
	bool looping = false;
	ALint state = AL_INITIAL;
	int generation = 0;
	ALint pendingOffset = 0;
	ALint startOffset = 0;
	double startMs = 0;
	float pitch = 1.0f;
};

ALenum g_error = AL_NO_ERROR;
std::unordered_map<ALuint, Buffer> g_buffers;
ALuint g_nextBuffer = 1;
std::unordered_map<ALuint, Source> g_sources;
std::vector<ALuint> g_freeSources;
ALuint g_nextSource = 1;
int g_nextSerial = 1;
// Unique for the run, as the serials: a reused source id must not read the "ended" value of its old source.
int g_nextGeneration = 1;
std::unordered_set<ALenum> g_loggedEnums;
int g_device = 0;
int g_context = 0;
bool g_contextCreated = false;

void SetError(ALenum error)
{
	if (g_error == AL_NO_ERROR)
		g_error = error;
}

void LogEnumOnce(const char *function, ALenum param)
{
	if (g_loggedEnums.insert(param).second)
		printf("web al: %s does not handle parameter 0x%x\n", function, param);
}

}

EM_JS(int, web_al_available, (), {
	return Module.webAudio ? 1 : 0;
});

EM_JS(void, web_al_cmd, (int op, int id, double a, double b, double c, double d, double e, double f), {
	if (Module.webAudio) Module.webAudio.cmd(op, id, a, b, c, d, e, f);
});

EM_JS(void, web_al_buffer, (int id, const void *data, int size, int channels, int bits, int frequency), {
	if (!Module.webAudio) return;
	const frames = Math.floor(size / (channels * bits / 8));
	const out = [];
	for (let c = 0; c < channels; c++) out.push(new Float32Array(frames));
	if (bits === 16) {
		const s = new Int16Array(HEAPU8.slice(data, data + frames * channels * 2).buffer);
		for (let i = 0; i < frames; i++)
			for (let c = 0; c < channels; c++) out[c][i] = s[i * channels + c] / 32768;
	} else {
		const s = HEAPU8.subarray(data, data + frames * channels);
		for (let i = 0; i < frames; i++)
			for (let c = 0; c < channels; c++) out[c][i] = (s[i * channels + c] - 128) / 128;
	}
	Module.webAudio.buffer(id, out, frequency);
});

EM_JS(int, web_al_ended, (int id), {
	return Module.webAudio ? Module.webAudio.ended(id) : 0;
});

EM_JS(int, web_al_processed, (int id), {
	return Module.webAudio ? Module.webAudio.processed(id) : 0;
});

EM_JS(int, web_al_running, (), {
	return Module.webAudio ? Module.webAudio.running() : 0;
});

EM_JS(void, web_al_flush_js, (), {
	if (Module.webAudio) Module.webAudio.flush();
});

static Source *FindSource(ALuint id)
{
	auto it = g_sources.find(id);
	if (it == g_sources.end()) {
		SetError(AL_INVALID_NAME);
		return nullptr;
	}
	return &it->second;
}

static int ProcessedCount(ALuint id, Source &s)
{
	const int done = std::max(web_al_processed(static_cast<int>(id)), s.stoppedSerial);
	int n = 0;
	for (const Queued &q : s.queue) {
		if (q.serial > done)
			break;
		++n;
	}
	return n;
}

static void UpdateState(ALuint id, Source &s)
{
	if (s.state != AL_PLAYING)
		return;
	if (!s.queue.empty() || s.buffer == 0) {
		if (ProcessedCount(id, s) == static_cast<int>(s.queue.size()))
			s.state = AL_STOPPED;
	} else if (web_al_ended(static_cast<int>(id)) == s.generation) {
		s.state = AL_STOPPED;
	}
}

// The page plays the stream; the worker knows only which buffers ended. Inside the current buffer,
// the offset follows the real time since the last buffer ended.
static ALint QueueSampleOffset(ALuint id, Source &s)
{
	UpdateState(id, s);
	if (s.state != AL_PLAYING)
		return 0;
	const int processed = ProcessedCount(id, s);
	const double now = emscripten_get_now();
	if (processed != s.queueClockProcessed) {
		s.queueClockProcessed = processed;
		s.queueClockMs = now;
	}
	if (processed >= static_cast<int>(s.queue.size()))
		return 0;
	auto it = g_buffers.find(s.queue[processed].buffer);
	if (it == g_buffers.end() || it->second.size == 0)
		return 0;
	const Buffer &b = it->second;
	const long long frames = b.size / (b.channels * b.bits / 8);
	const long long offset = static_cast<long long>((now - s.queueClockMs) * b.frequency / 1000.0);
	return static_cast<ALint>(std::min(offset, frames - 1));
}

static ALint CurrentOffset(ALuint id, Source &s)
{
	UpdateState(id, s);
	if (s.state != AL_PLAYING)
		return 0;
	auto it = g_buffers.find(s.buffer);
	if (it == g_buffers.end() || it->second.size == 0)
		return 0;
	const Buffer &b = it->second;
	const int frameBytes = b.channels * b.bits / 8;
	const double frames = (emscripten_get_now() - s.startMs) * s.pitch * b.frequency / 1000.0;
	long long offset = s.startOffset + static_cast<long long>(frames) * frameBytes;
	if (s.looping)
		offset %= b.size;
	else if (offset > b.size)
		offset = b.size;
	return static_cast<ALint>(offset - offset % frameBytes);
}

static void Play(ALuint id, Source &s, ALint offset)
{
	if (!s.queue.empty()) {
		s.state = AL_PLAYING;
		s.queueClockProcessed = ProcessedCount(id, s);
		s.queueClockMs = emscripten_get_now();
		web_al_cmd(kPlayQueue, static_cast<int>(id), 0, 0, 0, 0, 0, 0);
		return;
	}
	auto it = g_buffers.find(s.buffer);
	if (it == g_buffers.end()) {
		SetError(AL_INVALID_OPERATION);
		return;
	}
	const Buffer &b = it->second;
	const int frameBytes = b.channels * b.bits / 8;
	s.state = AL_PLAYING;
	s.generation = g_nextGeneration++;
	s.startOffset = offset;
	s.startMs = emscripten_get_now();
	web_al_cmd(kPlay, static_cast<int>(id), s.buffer, static_cast<double>(offset / frameBytes) / b.frequency,
		s.generation, s.looping ? 1 : 0, s.pitch, 0);
}

void web_al_flush()
{
	web_al_flush_js();
}

extern "C" {

ALCdevice *alcOpenDevice(const ALCchar *)
{
	if (!web_al_available()) {
		printf("web al: no page audio (Node or a Worker without the audio bridge), no sound device\n");
		return nullptr;
	}
	return reinterpret_cast<ALCdevice *>(&g_device);
}

ALCboolean alcCloseDevice(ALCdevice *)
{
	return ALC_TRUE;
}

ALCcontext *alcCreateContext(ALCdevice *device, const ALCint *)
{
	if (!device)
		return nullptr;
	g_contextCreated = true;
	return reinterpret_cast<ALCcontext *>(&g_context);
}

void alcDestroyContext(ALCcontext *)
{
	g_contextCreated = false;
}

// Only the movie player asks. Until a user gesture starts the page audio, the queued sound would not
// play and the movie clock would stop, so the movie plays without sound.
ALCcontext *alcGetCurrentContext(void)
{
	if (!g_contextCreated)
		return nullptr;
	if (!web_al_running()) {
		printf("web al: the page audio does not run yet (no user gesture), no current context\n");
		return nullptr;
	}
	return reinterpret_cast<ALCcontext *>(&g_context);
}

ALCboolean alcMakeContextCurrent(ALCcontext *)
{
	return ALC_TRUE;
}

ALenum alGetError(void)
{
	ALenum e = g_error;
	g_error = AL_NO_ERROR;
	return e;
}

void alGenBuffers(ALsizei n, ALuint *buffers)
{
	for (ALsizei i = 0; i < n; ++i) {
		buffers[i] = g_nextBuffer++;
		g_buffers[buffers[i]] = Buffer();
	}
}

void alDeleteBuffers(ALsizei n, const ALuint *buffers)
{
	for (ALsizei i = 0; i < n; ++i) {
		if (buffers[i] && g_buffers.erase(buffers[i]))
			web_al_cmd(kDeleteBuffer, static_cast<int>(buffers[i]), 0, 0, 0, 0, 0, 0);
	}
}

void alBufferData(ALuint buffer, ALenum format, const ALvoid *data, ALsizei size, ALsizei frequency)
{
	auto it = g_buffers.find(buffer);
	if (it == g_buffers.end()) {
		SetError(AL_INVALID_NAME);
		return;
	}
	Buffer &b = it->second;
	switch (format) {
	case AL_FORMAT_MONO8: b.channels = 1; b.bits = 8; break;
	case AL_FORMAT_MONO16: b.channels = 1; b.bits = 16; break;
	case AL_FORMAT_STEREO8: b.channels = 2; b.bits = 8; break;
	case AL_FORMAT_STEREO16: b.channels = 2; b.bits = 16; break;
	default:
		SetError(AL_INVALID_ENUM);
		return;
	}
	if (frequency <= 0 || size < 0) {
		SetError(AL_INVALID_VALUE);
		return;
	}
	b.size = size;
	b.frequency = frequency;
	web_al_buffer(static_cast<int>(buffer), data, size, b.channels, b.bits, frequency);
}

void alGetBufferi(ALuint buffer, ALenum param, ALint *value)
{
	auto it = g_buffers.find(buffer);
	if (it == g_buffers.end()) {
		SetError(AL_INVALID_NAME);
		return;
	}
	const Buffer &b = it->second;
	switch (param) {
	case AL_SIZE: *value = b.size; break;
	case AL_CHANNELS: *value = b.channels; break;
	case AL_BITS: *value = b.bits; break;
	case AL_FREQUENCY: *value = b.frequency; break;
	default:
		LogEnumOnce("alGetBufferi", param);
		SetError(AL_INVALID_ENUM);
	}
}

void alGenSources(ALsizei n, ALuint *sources)
{
	for (ALsizei i = 0; i < n; ++i) {
		ALuint id;
		if (!g_freeSources.empty()) {
			id = g_freeSources.back();
			g_freeSources.pop_back();
		} else if (g_nextSource < kMaxSources) {
			id = g_nextSource++;
		} else {
			printf("web al: all %u sources are in use\n", kMaxSources - 1);
			SetError(AL_OUT_OF_MEMORY);
			return;
		}
		g_sources[id] = Source();
		sources[i] = id;
	}
}

void alDeleteSources(ALsizei n, const ALuint *sources)
{
	for (ALsizei i = 0; i < n; ++i) {
		if (sources[i] && g_sources.erase(sources[i])) {
			web_al_cmd(kDeleteSource, static_cast<int>(sources[i]), 0, 0, 0, 0, 0, 0);
			g_freeSources.push_back(sources[i]);
		}
	}
}

void alSourcePlay(ALuint source)
{
	if (Source *s = FindSource(source)) {
		Play(source, *s, s->pendingOffset);
		s->pendingOffset = 0;
	}
}

void alSourceStop(ALuint source)
{
	if (Source *s = FindSource(source)) {
		// The page can still play a node that the state here calls stopped, so always send the stop.
		web_al_cmd(kStop, static_cast<int>(source), 0, 0, 0, 0, 0, 0);
		// OpenAL: a stop marks every queued buffer as processed.
		if (!s->queue.empty())
			s->stoppedSerial = s->queue.back().serial;
		s->state = AL_STOPPED;
		s->pendingOffset = 0;
	}
}

void alSourcei(ALuint source, ALenum param, ALint value)
{
	Source *s = FindSource(source);
	if (!s)
		return;
	switch (param) {
	case AL_BUFFER:
		if (value && !g_buffers.count(static_cast<ALuint>(value))) {
			SetError(AL_INVALID_VALUE);
			return;
		}
		s->buffer = static_cast<ALuint>(value);
		break;
	case AL_SOURCE_RELATIVE:
		s->relative = value != AL_FALSE;
		break;
	case AL_LOOPING:
		s->looping = value != AL_FALSE;
		web_al_cmd(kLoop, static_cast<int>(source), s->looping ? 1 : 0, 0, 0, 0, 0, 0);
		break;
	case AL_BYTE_OFFSET:
		UpdateState(source, *s);
		if (s->state == AL_PLAYING)
			Play(source, *s, value);
		else
			s->pendingOffset = value;
		break;
	default:
		LogEnumOnce("alSourcei", param);
		SetError(AL_INVALID_ENUM);
	}
}

void alSourcef(ALuint source, ALenum param, ALfloat value)
{
	Source *s = FindSource(source);
	if (!s)
		return;
	switch (param) {
	case AL_GAIN:
		web_al_cmd(kGain, static_cast<int>(source), value, 0, 0, 0, 0, 0);
		break;
	case AL_REFERENCE_DISTANCE:
		web_al_cmd(kReferenceDistance, static_cast<int>(source), value, 0, 0, 0, 0, 0);
		break;
	case AL_MAX_DISTANCE:
		web_al_cmd(kMaxDistance, static_cast<int>(source), value, 0, 0, 0, 0, 0);
		break;
	case AL_BYTE_OFFSET:
		alSourcei(source, param, static_cast<ALint>(value));
		break;
	case AL_PITCH:
		if (value <= 0.0f) {
			SetError(AL_INVALID_VALUE);
			return;
		}
		if (value == s->pitch)
			break;
		// The offset clock runs at the pitch, so restart it from the offset at the old pitch.
		if (s->state == AL_PLAYING) {
			s->startOffset = CurrentOffset(source, *s);
			s->startMs = emscripten_get_now();
		}
		s->pitch = value;
		web_al_cmd(kPitch, static_cast<int>(source), value, 0, 0, 0, 0, 0);
		break;
	default:
		LogEnumOnce("alSourcef", param);
		SetError(AL_INVALID_ENUM);
	}
}

void alSource3f(ALuint source, ALenum param, ALfloat x, ALfloat y, ALfloat z)
{
	if (!FindSource(source))
		return;
	switch (param) {
	case AL_POSITION:
		web_al_cmd(kPosition, static_cast<int>(source), x, y, z, 0, 0, 0);
		break;
	case AL_VELOCITY:
		// Web Audio has no Doppler effect.
		break;
	default:
		LogEnumOnce("alSource3f", param);
		SetError(AL_INVALID_ENUM);
	}
}

void alSource3i(ALuint source, ALenum param, ALint x, ALint y, ALint z)
{
	alSource3f(source, param, static_cast<ALfloat>(x), static_cast<ALfloat>(y), static_cast<ALfloat>(z));
}

void alGetSourcei(ALuint source, ALenum param, ALint *value)
{
	Source *s = FindSource(source);
	if (!s)
		return;
	switch (param) {
	case AL_SOURCE_STATE:
		UpdateState(source, *s);
		*value = s->state;
		break;
	case AL_BYTE_OFFSET:
		*value = CurrentOffset(source, *s);
		break;
	case AL_BUFFER:
		*value = static_cast<ALint>(s->buffer);
		break;
	case AL_BUFFERS_QUEUED:
		*value = static_cast<ALint>(s->queue.size());
		break;
	case AL_BUFFERS_PROCESSED:
		*value = ProcessedCount(source, *s);
		break;
	case AL_SAMPLE_OFFSET:
		*value = QueueSampleOffset(source, *s);
		break;
	default:
		LogEnumOnce("alGetSourcei", param);
		SetError(AL_INVALID_ENUM);
	}
}

void alSourceQueueBuffers(ALuint source, ALsizei n, const ALuint *buffers)
{
	Source *s = FindSource(source);
	if (!s)
		return;
	if (s->buffer) {
		SetError(AL_INVALID_OPERATION);
		return;
	}
	for (ALsizei i = 0; i < n; ++i) {
		if (!g_buffers.count(buffers[i])) {
			SetError(AL_INVALID_NAME);
			return;
		}
	}
	for (ALsizei i = 0; i < n; ++i) {
		const int serial = g_nextSerial++;
		s->queue.push_back({buffers[i], serial});
		web_al_cmd(kQueue, static_cast<int>(source), buffers[i], serial, s->relative ? 1 : 0, 0, 0, 0);
	}
}

void alSourceUnqueueBuffers(ALuint source, ALsizei n, ALuint *buffers)
{
	Source *s = FindSource(source);
	if (!s)
		return;
	if (n > ProcessedCount(source, *s)) {
		SetError(AL_INVALID_VALUE);
		return;
	}
	for (ALsizei i = 0; i < n; ++i) {
		buffers[i] = s->queue.front().buffer;
		s->queue.pop_front();
	}
	s->queueClockProcessed -= n;
}

void alListener3f(ALenum param, ALfloat x, ALfloat y, ALfloat z)
{
	if (param == AL_POSITION) {
		web_al_cmd(kListenerPosition, 0, x, y, z, 0, 0, 0);
	} else if (param != AL_VELOCITY) {
		LogEnumOnce("alListener3f", param);
		SetError(AL_INVALID_ENUM);
	}
}

void alListenerfv(ALenum param, const ALfloat *values)
{
	if (param == AL_ORIENTATION) {
		web_al_cmd(kListenerOrientation, 0, values[0], values[1], values[2], values[3], values[4], values[5]);
	} else {
		LogEnumOnce("alListenerfv", param);
		SetError(AL_INVALID_ENUM);
	}
}

}
