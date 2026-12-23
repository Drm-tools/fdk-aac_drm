/* Live Icecast player for FDK AAC. See NOTICE for licensing terms. */
#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <curl/curl.h>
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
#include "aacdecoder_lib.h"

typedef struct {
    CURL *http;
    HANDLE_AACDECODER decoder;
    TRANSPORT_TYPE transport;
    SDL_AudioDeviceID device;
    int pcm, rate, channels;
    unsigned skipped, failed;
} Player;

static int output(Player *p, INT_PCM *pcm) {
    CStreamInfo *info = aacDecoder_GetStreamInfo(p->decoder);
    if (!info || info->numChannels < 1 || info->numChannels > 2 ||
        info->sampleRate <= 0 || info->frameSize <= 0 || info->frameSize > 4096) {
        fprintf(stderr, "Unsupported audio configuration\n");
        return 0;
    }
    if (!p->rate) {
        p->rate = info->sampleRate;
        p->channels = info->numChannels;
        p->skipped = info->outputDelay;
        fprintf(stderr, "%s, AOT %d, %d Hz, %d channel(s)\n",
                p->transport == TT_MP4_LOAS ? "LOAS" : "ADTS",
                info->aot, p->rate, p->channels);
        if (!p->pcm) {
            SDL_AudioSpec spec = {0};
            spec.freq = p->rate;
            spec.channels = (Uint8)p->channels;
            spec.format = AUDIO_S16SYS;
            spec.samples = 1024;
            p->device = SDL_OpenAudioDevice(NULL, 0, &spec, NULL, 0);
            if (!p->device) {
                fprintf(stderr, "Audio device: %s\n", SDL_GetError());
                return 0;
            }
        }
    }
    if (p->rate != info->sampleRate || p->channels != info->numChannels) {
        fprintf(stderr, "Stream format changed, reopen the station\n");
        return 0;
    }
    unsigned skip = SDL_min(p->skipped, (unsigned)info->frameSize);
    p->skipped -= skip;
    pcm += skip * p->channels;
    unsigned samples = (info->frameSize - skip) * p->channels;
    if (!samples) return 1;
    if (p->pcm)
        return fwrite(pcm, sizeof(*pcm), samples, stdout) == samples;

    /* Icecast sends bursts. Buffer half a second and bound the queue. */
    Uint32 bytesPerSec = p->rate * p->channels * sizeof(*pcm);
    if (SDL_QueueAudio(p->device, pcm, samples * sizeof(*pcm)) < 0) {
        fprintf(stderr, "Audio queue: %s\n", SDL_GetError());
        return 0;
    }
    if (SDL_GetAudioDeviceStatus(p->device) == SDL_AUDIO_PAUSED &&
        SDL_GetQueuedAudioSize(p->device) >= bytesPerSec / 2)
        SDL_PauseAudioDevice(p->device, 0);
    while (SDL_GetQueuedAudioSize(p->device) > 2 * bytesPerSec) {
        if (SDL_GetAudioDeviceStatus(p->device) != SDL_AUDIO_PLAYING) return 0;
        SDL_Delay(10);
    }
    return 1;
}

static size_t receive(char *data, size_t size, size_t count, void *opaque) {
    Player *p = opaque;
    if (!p->decoder) {
        if (p->transport == TT_UNKNOWN) {
            char *type = NULL;
            curl_easy_getinfo(p->http, CURLINFO_CONTENT_TYPE, &type);
            p->transport = type && (!SDL_strncasecmp(type, "audio/usac", 10) ||
                                    !SDL_strncasecmp(type, "audio/mp4a-latm", 15))
                         ? TT_MP4_LOAS : TT_MP4_ADTS;
        }
        p->decoder = aacDecoder_Open(p->transport, 1);
        if (!p->decoder) return 0;
    }

    /* Feed arbitrary network boundaries, including partial initial frames.
       FDK retains incomplete data and scans for the next sync word. */
    UCHAR *ptr = (UCHAR *)data;
    UINT left = (UINT)(size * count);
    while (left) {
        UINT before = left;
        if (aacDecoder_Fill(p->decoder, &ptr, &before, &left) != AAC_DEC_OK)
            return 0;
        ptr += before - left;
        for (;;) {
            INT_PCM pcm[2 * 4096];
            AAC_DECODER_ERROR err = aacDecoder_DecodeFrame(
                p->decoder, pcm, sizeof(pcm) / sizeof(*pcm), 0);
            if (err == AAC_DEC_NOT_ENOUGH_BITS) break;
            if (err != AAC_DEC_OK) {
                /* A late join can precede the next StreamMuxConfig. */
                if (++p->failed > 256) {
                    fprintf(stderr, "Cannot synchronize decoder (0x%x)\n", err);
                    return 0;
                }
                continue;
            }
            p->failed = 0;
            if (!output(p, pcm)) return 0;
        }
        if (left == before) return 0;
    }
    return size * count;
}

int main(int argc, char **argv) {
    Player p = {0};
    p.transport = TT_UNKNOWN;
    int i;
    for (i = 1; i < argc - 1; ++i) {
        if (!strcmp(argv[i], "--loas")) p.transport = TT_MP4_LOAS;
        else if (!strcmp(argv[i], "--adts")) p.transport = TT_MP4_ADTS;
        else if (!strcmp(argv[i], "--pcm")) p.pcm = 1;
        else break;
    }
    if (i != argc - 1 || argv[i][0] == '-') {
        fprintf(stderr, "Usage: %s [--loas | --adts] [--pcm] HTTP(S)-URL\n", argv[0]);
        return 2;
    }
    SDL_SetMainReady();
    SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");
    if (!p.pcm && SDL_Init(SDL_INIT_AUDIO) < 0) {
        fprintf(stderr, "SDL: %s\n", SDL_GetError());
        return 1;
    }
#ifdef _WIN32
    if (p.pcm) _setmode(_fileno(stdout), _O_BINARY);
#endif
    int result = 1;
    if (curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK) goto done;
    p.http = curl_easy_init();
    if (!p.http) goto cleanup;
    curl_easy_setopt(p.http, CURLOPT_URL, argv[i]);
#if LIBCURL_VERSION_NUM >= 0x075500
    curl_easy_setopt(p.http, CURLOPT_PROTOCOLS_STR, "http,https");
#else
    curl_easy_setopt(p.http, CURLOPT_PROTOCOLS, CURLPROTO_HTTP | CURLPROTO_HTTPS);
#endif
    curl_easy_setopt(p.http, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(p.http, CURLOPT_MAXREDIRS, 5L);
    curl_easy_setopt(p.http, CURLOPT_FAILONERROR, 1L);
    curl_easy_setopt(p.http, CURLOPT_CONNECTTIMEOUT, 10L);
    curl_easy_setopt(p.http, CURLOPT_LOW_SPEED_LIMIT, 1L);
    curl_easy_setopt(p.http, CURLOPT_LOW_SPEED_TIME, 15L);
    curl_easy_setopt(p.http, CURLOPT_WRITEFUNCTION, receive);
    curl_easy_setopt(p.http, CURLOPT_WRITEDATA, &p);
    CURLcode code = curl_easy_perform(p.http);
    if (code != CURLE_OK) fprintf(stderr, "%s\n", curl_easy_strerror(code));
    else if (!p.rate) fprintf(stderr, "No audio decoded\n");
    else {
        if (p.device) {
            SDL_PauseAudioDevice(p.device, 0);
            while (SDL_GetQueuedAudioSize(p.device) &&
                   SDL_GetAudioDeviceStatus(p.device) == SDL_AUDIO_PLAYING)
                SDL_Delay(10);
        }
        result = p.pcm && fflush(stdout) != 0;
    }
    curl_easy_cleanup(p.http);
cleanup:
    curl_global_cleanup();
done:
    if (p.device) SDL_CloseAudioDevice(p.device);
    if (p.decoder) aacDecoder_Close(p.decoder);
    SDL_Quit();
    return result;
}
