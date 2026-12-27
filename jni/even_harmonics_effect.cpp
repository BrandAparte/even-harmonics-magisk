#include <cstdlib>
#include <cstring>
#include <cmath>
#include <android/log.h>
#include <hardware/audio_effect.h>

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "EvenHarmonics", __VA_ARGS__)

static const effect_uuid_t EFFECT_TYPE_EVEN_HARMONICS = {
    0xe4a7c810, 0x9b32, 0x11ef, 0x8a1c, {0x02, 0x42, 0xac, 0x12, 0x00, 0x01}
};

static const effect_uuid_t EFFECT_UUID_EVEN_HARMONICS = {
    0xe4a7c810, 0x9b32, 0x11ef, 0x8a1c, {0x02, 0x42, 0xac, 0x12, 0x00, 0x02}
};

static const effect_descriptor_t gDescriptor = {
    EFFECT_TYPE_EVEN_HARMONICS,
    EFFECT_UUID_EVEN_HARMONICS,
    EFFECT_CONTROL_API_VERSION,
    EFFECT_FLAG_TYPE_INSERT | EFFECT_FLAG_INSERT_LAST | EFFECT_FLAG_VOLUME_IND,
    0,
    1,
    "EvenHarmonics 2nd-Order",
    "CustomDSP"
};

struct EvenHarmonicsContext {
    const struct effect_interface_s *itfe;
    effect_config_t config;
    bool enabled;
    float drive;
    float trim;
    float dc_r;
    float prev_in[2];
    float prev_out[2];
};

static inline float process_sample(EvenHarmonicsContext *ctx, float x, int ch) {
    float s = x * ctx->trim;
    float shaped = s + ctx->drive * (s * s);
    float y = (shaped - ctx->prev_in[ch]) + ctx->dc_r * ctx->prev_out[ch];
    ctx->prev_in[ch] = shaped;
    ctx->prev_out[ch] = y;
    if (y > 1.0f) y = 1.0f;
    else if (y < -1.0f) y = -1.0f;
    return y;
}

static int32_t EvenHarmonics_process(effect_handle_t self, audio_buffer_t *inBuffer, audio_buffer_t *outBuffer) {
    EvenHarmonicsContext *ctx = (EvenHarmonicsContext *)self;
    if (!ctx || !inBuffer || !outBuffer || !inBuffer->raw || !outBuffer->raw) {
        return -EINVAL;
    }

    const size_t frames = inBuffer->frameCount;
    const uint32_t channels = (ctx->config.inputCfg.channels == AUDIO_CHANNEL_OUT_MONO) ? 1 : 2;
    const bool accumulate = (ctx->config.outputCfg.accessMode == EFFECT_BUFFER_ACCESS_ACCUMULATE);
    const bool is_float = (ctx->config.inputCfg.format == AUDIO_FORMAT_PCM_FLOAT);

    if (!ctx->enabled) {
        if (!is_float) {
            if (!accumulate && inBuffer->s16 != outBuffer->s16) {
                memcpy(outBuffer->s16, inBuffer->s16, frames * channels * sizeof(int16_t));
            } else if (accumulate) {
                for (size_t i = 0; i < frames * channels; ++i) {
                    int32_t sum = (int32_t)outBuffer->s16[i] + (int32_t)inBuffer->s16[i];
                    outBuffer->s16[i] = (sum > 32767) ? 32767 : ((sum < -32768) ? -32768 : (int16_t)sum);
                }
            }
        } else {
            if (!accumulate && inBuffer->f32 != outBuffer->f32) {
                memcpy(outBuffer->f32, inBuffer->f32, frames * channels * sizeof(float));
            } else if (accumulate) {
                for (size_t i = 0; i < frames * channels; ++i) {
                    outBuffer->f32[i] += inBuffer->f32[i];
                }
            }
        }
        return 0;
    }

    if (!is_float) {
        for (size_t f = 0; f < frames; ++f) {
            for (uint32_t ch = 0; ch < channels; ++ch) {
                size_t idx = f * channels + ch;
                float x = (float)inBuffer->s16[idx] / 32768.0f;
                float y = process_sample(ctx, x, ch & 1);
                int32_t out_i16 = (int32_t)lrintf(y * 32767.0f);
                if (accumulate) out_i16 += (int32_t)outBuffer->s16[idx];
                outBuffer->s16[idx] = (out_i16 > 32767) ? 32767 : ((out_i16 < -32768) ? -32768 : (int16_t)out_i16);
            }
        }
    } else {
        for (size_t f = 0; f < frames; ++f) {
            for (uint32_t ch = 0; ch < channels; ++ch) {
                size_t idx = f * channels + ch;
                float y = process_sample(ctx, inBuffer->f32[idx], ch & 1);
                outBuffer->f32[idx] = accumulate ? (outBuffer->f32[idx] + y) : y;
            }
        }
    }
    return 0;
}

static int32_t EvenHarmonics_command(effect_handle_t self, uint32_t cmdCode, uint32_t cmdSize, void *pCmdData, uint32_t *replySize, void *pReplyData) {
    EvenHarmonicsContext *ctx = (EvenHarmonicsContext *)self;
    if (!ctx) return -EINVAL;

    switch (cmdCode) {
        case EFFECT_CMD_INIT:
            if (replySize && *replySize >= sizeof(int) && pReplyData) *(int *)pReplyData = 0;
            return 0;

        case EFFECT_CMD_SET_CONFIG: {
            if (pCmdData && cmdSize >= sizeof(effect_config_t)) {
                effect_config_t *cfg = (effect_config_t *)pCmdData;
                ctx->config = *cfg;
                if (ctx->config.outputCfg.format == 0) {
                    ctx->config.outputCfg.format = ctx->config.inputCfg.format;
                }
                float sr = (cfg->inputCfg.samplingRate > 0) ? (float)cfg->inputCfg.samplingRate : 48000.0f;
                ctx->dc_r = 1.0f - (2.0f * 3.14159265f * 5.0f / sr);
                LOGI("SET_CONFIG sr=%u inFmt=%u outFmt=%u ch=%u",
                     cfg->inputCfg.samplingRate, cfg->inputCfg.format, cfg->outputCfg.format, cfg->inputCfg.channels);
            }
            if (replySize && *replySize >= sizeof(int) && pReplyData) *(int *)pReplyData = 0;
            return 0;
        }

        case EFFECT_CMD_GET_CONFIG:
            if (!pReplyData || !replySize || *replySize < sizeof(effect_config_t)) return -EINVAL;
            *(effect_config_t *)pReplyData = ctx->config;
            return 0;

        case EFFECT_CMD_RESET:
            ctx->prev_in[0] = ctx->prev_in[1] = 0.0f;
            ctx->prev_out[0] = ctx->prev_out[1] = 0.0f;
            return 0;

        case EFFECT_CMD_ENABLE:
            ctx->enabled = true;
            LOGI("Effect ENABLED (drive=%.2f)", ctx->drive);
            if (replySize && *replySize >= sizeof(int) && pReplyData) *(int *)pReplyData = 0;
            return 0;

        case EFFECT_CMD_DISABLE:
            ctx->enabled = false;
            LOGI("Effect DISABLED");
            if (replySize && *replySize >= sizeof(int) && pReplyData) *(int *)pReplyData = 0;
            return 0;

        default:
            if (replySize && *replySize >= sizeof(int) && pReplyData) *(int *)pReplyData = 0;
            return 0;
    }
}

static int32_t EvenHarmonics_get_descriptor(effect_handle_t self, effect_descriptor_t *pDescriptor) {
    (void)self;
    if (!pDescriptor) return -EINVAL;
    *pDescriptor = gDescriptor;
    return 0;
}

static const struct effect_interface_s gInterface = {
    EvenHarmonics_process,
    EvenHarmonics_command,
    EvenHarmonics_get_descriptor,
    nullptr
};

extern "C" int32_t EvenHarmonics_Create(const effect_uuid_t *uuid, int32_t sessionId, int32_t ioId, effect_handle_t *pHandle) {
    (void)sessionId;
    (void)ioId;
    if (!uuid || !pHandle) return -EINVAL;
    if (memcmp(uuid, &EFFECT_UUID_EVEN_HARMONICS, sizeof(effect_uuid_t)) != 0) return -ENOENT;

    EvenHarmonicsContext *ctx = (EvenHarmonicsContext *)calloc(1, sizeof(EvenHarmonicsContext));
    if (!ctx) return -ENOMEM;

    ctx->itfe = &gInterface;
    ctx->enabled = true;
    ctx->drive = 0.20f;
    ctx->trim = 0.847f;
    ctx->dc_r = 0.9993f;
    ctx->config.inputCfg.samplingRate = 48000;
    ctx->config.inputCfg.channels = AUDIO_CHANNEL_OUT_STEREO;
    ctx->config.inputCfg.format = AUDIO_FORMAT_PCM_16_BIT;
    ctx->config.outputCfg = ctx->config.inputCfg;

    *pHandle = (effect_handle_t)ctx;
    LOGI("Created EvenHarmonics instance");
    return 0;
}

extern "C" int32_t EvenHarmonics_Release(effect_handle_t handle) {
    if (!handle) return -EINVAL;
    free(handle);
    return 0;
}

extern "C" int32_t EvenHarmonics_GetDescriptor(const effect_uuid_t *uuid, effect_descriptor_t *pDescriptor) {
    if (!uuid || !pDescriptor) return -EINVAL;
    if (memcmp(uuid, &EFFECT_UUID_EVEN_HARMONICS, sizeof(effect_uuid_t)) != 0) return -ENOENT;
    *pDescriptor = gDescriptor;
    return 0;
}

extern "C" __attribute__((visibility("default"))) audio_effect_library_t AUDIO_EFFECT_LIBRARY_INFO_SYM = {
    .tag = AUDIO_EFFECT_LIBRARY_TAG,
    .version = EFFECT_LIBRARY_API_VERSION,
    .name = "EvenHarmonics 2nd-Order Library",
    .implementor = "CustomDSP",
    .create_effect = EvenHarmonics_Create,
    .release_effect = EvenHarmonics_Release,
    .get_descriptor = EvenHarmonics_GetDescriptor
};
