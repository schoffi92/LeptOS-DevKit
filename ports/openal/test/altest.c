/* altest.c - OpenAL through the LeptOS backend, for the host tests (with
 * audiod_standin.c) and on LeptOS: the device's name, then a tone of
 * 440 Hz on the left for a second and one of 880 Hz on the right for a
 * second, from one mono buffer each, positioned in 3D.
 *
 *   altest             exit status 0 if OpenAL did all it was asked
 *   altest --absent    expect no device (no audiod): exit 0 if none opens
 */
#include <AL/al.h>
#include <AL/alc.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define RATE 44100

static int fail(const char *what)
{
    printf("FAIL %s (al %#x)\n", what, alGetError());
    return 1;
}

static ALuint tone(double hz)
{
    static short samples[RATE];
    for (int i = 0; i < RATE; i++)
        samples[i] = (short)(12000 * sin(2 * M_PI * hz * i / RATE));
    ALuint buf;
    alGenBuffers(1, &buf);
    alBufferData(buf, AL_FORMAT_MONO16, samples, sizeof samples, RATE);
    return buf;
}

static int play(ALuint buf, float x)
{
    ALuint src;
    alGenSources(1, &src);
    alSourcei(src, AL_BUFFER, (ALint)buf);
    alSource3f(src, AL_POSITION, x, 0.0f, -0.25f);
    alSourcePlay(src);
    ALint state = AL_PLAYING;
    for (int i = 0; i < 300 && state == AL_PLAYING; i++) {
        usleep(10000);
        alGetSourcei(src, AL_SOURCE_STATE, &state);
    }
    alDeleteSources(1, &src);
    return state == AL_STOPPED && alGetError() == AL_NO_ERROR;
}

int main(int argc, char **argv)
{
    ALCdevice *dev = alcOpenDevice(NULL);
    if (argc > 1 && strcmp(argv[1], "--absent") == 0) {
        printf("%s no device without audiod\n", dev ? "FAIL" : "PASS");
        return dev != NULL;
    }
    if (!dev)
        return fail("alcOpenDevice");
    const char *name = alcGetString(dev, ALC_ALL_DEVICES_SPECIFIER);
    printf("%s device name: %s\n", name && strcmp(name, "LeptOS Audio") == 0 ? "PASS" : "FAIL",
           name ? name : "(none)");

    ALCint attrs[] = {ALC_FREQUENCY, RATE, 0};
    ALCcontext *ctx = alcCreateContext(dev, attrs);
    if (!ctx || !alcMakeContextCurrent(ctx))
        return fail("alcCreateContext");
    ALCint freq = 0;
    alcGetIntegerv(dev, ALC_FREQUENCY, 1, &freq);
    printf("%s device rate: %d\n", freq == RATE ? "PASS" : "FAIL", freq);

    ALuint low = tone(440), high = tone(880);
    int ok = play(low, -1.0f);
    ok = play(high, 1.0f) && ok;
    printf("%s two sources played to the end\n", ok ? "PASS" : "FAIL");
    usleep(300000);         /* let the mixer render the tail */

    alDeleteBuffers(1, &low);
    alDeleteBuffers(1, &high);
    alcMakeContextCurrent(NULL);
    alcDestroyContext(ctx);
    alcCloseDevice(dev);
    return ok && freq == RATE ? 0 : 1;
}
