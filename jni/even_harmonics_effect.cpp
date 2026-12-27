#include <cmath>
#include <cstdlib>
#include <cstring>
#include <hardware/audio_effect.h>

// Custom UUIDs for EvenHarmonics 2nd-Order AudioEffect
// Type UUID: e4a7c810-9b32-11ef-8a1c-0242ac120001
// Effect UUID: e4a7c810-9b32-11ef-8a1c-0242ac120002
static const effect_uuid_t EFFECT_TYPE_EVEN_HARMONICS = {
    0xe4a7c810, 0x9b32, 0x11ef, 0x8a1c, {0x02, 0x42, 0xac, 0x12, 0x00, 0x01}
};

static const effect_uuid_t EFFECT_IMPL_EVEN_HARMONICS = {
    0xe4a7c810, 0x9b32, 0x11ef, 0x8a1c, {0x02, 0x42, 0xac, 0x12, 0x00, 0x02}
};

static const effect_descriptor_t gDescriptor = {
    EFFECT_TYPE_EVEN_HARMONICS,
    EFFECT_IMPL_EVEN_HARMONICS,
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
    float out_trim;
    float dc_r;
    float prev_in_l;
    float prev_out_l;
    float prev_in_r;
    float prev_out_r;
};

static void reset_state(EvenHarmonicsContext *ctx) {
    ctx->prev_in_l = 0.0f;
    ctx->prev_out_l = 0.0f;
    ctx->prev_in_r = 0.0f;
    ctx->prev_out_r = 0.0f;
}

static void configure_defaults(EvenHarmonicsContext *ctx) {
    // 20% 2nd-order even harmonic warmth (y = x + 0.20 * x^2)
    ctx->drive = 0.20f;
    // Headroom trim: 1 / (1 + 0.20) = 0.8333f (-1.58 dB) so positive peaks never clip
    ctx->out_trim = 1.0f / (1.0f + ctx->drive);
    // ~5 Hz 1-pole DC blocker at 48 kHz
    ctx->dc_r = 0.9993f;
}

static int EvenHarmonics_process(effect_handle_t self,
                                 audio_buffer_t *inBuffer,
                                 audio_buffer_t *outBuffer) {
    EvenHarmonicsContext *ctx = (EvenHarmonicsContext *)self;
    if (ctx == nullptr || inBuffer == nullptr || outBuffer == nullptr ||
        inBuffer->raw == nullptr || outBuffer->raw == nullptr) {
        return -EINVAL;
    }

    const size_t frames = inBuffer->frameCount;
    const uint32_t ch_mask = ctx->config.inputCfg.channels;
    const size_t channels = (ch_mask == AUDIO_CHANNEL_OUT_MONO) ? 1 : 2;
    const size_t samples = frames * channels;

    const bool is_float = (ctx->config.inputCfg.format == AUDIO_FORMAT_PCM_FLOAT);
    const bool accumulate = (ctx->config.outputCfg.accessMode == EFFECT_BUFFER_ACCESS_ACCUMULATE);

    if (!ctx->enabled) {
        if (inBuffer->raw != outBuffer->raw) {
            if (is_float) {
                if (accumulate) {
                    for (size_t i = 0; i < samples; ++i) outBuffer->f32[i] += inBuffer->f32[i];
                } else {
                    memcpy(outBuffer->f32, inBuffer->f32, samples * sizeof(float));
                }
            } else {
                if (accumulate) {
                    for (size_t i = 0; i < samples; ++i) {
                        int32_t v = (int32_t)outBuffer->s16[i] + (int32_t)inBuffer->s16[i];
                        if (v > 32767) v = 32767;
                        if (v < -32768) v = -32768;
                        outBuffer->s16[i] = (int16_t)v;
                    }
                } else {
                    memcpy(outBuffer->s16, inBuffer->s16, samples * sizeof(int16_t));
                }
            }
        }
        return 0;
    }

    const float drive = ctx->drive;
    const float trim = ctx->out_trim;
    const float r = ctx->dc_r;

    for (size_t f = 0; f < frames; ++f) {
        for (size_t c = 0; c < channels; ++c) {
            const size_t idx = f * channels + c;
            float x = is_float ? inBuffer->f32[idx] : (inBuffer->s16[idx] / 32768.0f);

            // Soft clamp safety guard
            if (x > 1.0f) x = 1.0f;
            if (x < -1.0f) x = -1.0f;

            // Pure 2nd-order asymmetric transfer curve + headroom trim
            float shaped = (x + drive * (x * x)) * trim;

            // 1-pole high-pass DC blocker
            float y;
            if (c == 0) {
                y = (shaped - ctx->prev_in_l) + r * ctx->prev_out_l;
                ctx->prev_in_l = shaped;
                ctx->prev_out_l = y;
            } else {
                y = (shaped - ctx->prev_in_r) + r * ctx->prev_out_r;
                ctx->prev_in_r = shaped;
                ctx->prev_out_r = y;
            }

            if (is_float) {
                outBuffer->f32[idx] = accumulate ? (outBuffer->f32[idx] + y) : y;
            } else {
                if (y > 1.0f) y = 1.0f;
                if (y < -1.0f) y = -1.0f;
                int32_t s = (int32_t)(y * 32767.0f);
                if (accumulate) {
                    s += outBuffer->s16[idx];
                    if (s > 32767) s = 32767;
                    if (s < -32768) s = -32768;
                }
                outBuffer->s16[idx] = (int16_t)s;
            }
        }
    }

    return 0;
}

static int EvenHarmonics_command(effect_handle_t self,
                                 uint32_t cmdCode,
                                 uint32_t cmdSize,
                                 void *pCmdData,
                                 uint32_t *replySize,
                                 void *pReplyData) {
    EvenHarmonicsContext *ctx = (EvenHarmonicsContext *)self;
    if (ctx == nullptr) return -EINVAL;

    switch (cmdCode) {
        case EFFECT_CMD_INIT:
            if (pReplyData == nullptr || replySize == nullptr || *replySize != sizeof(int)) {
                return -EINVAL;
            }
            configure_defaults(ctx);
            reset_state(ctx);
            *(int *)pReplyData = 0;
            return 0;

        case EFFECT_CMD_SET_CONFIG:
            if (pCmdData == nullptr || cmdSize != sizeof(effect_config_t) ||
                pReplyData == nullptr || replySize == nullptr || *replySize != sizeof(int)) {
                return -EINVAL;
            }
            ctx->config = *(effect_config_t *)pCmdData;
            if (ctx->config.inputCfg.samplingRate > 0) {
                float sr = (float)ctx->config.inputCfg.samplingRate;
                ctx->dc_r = 1.0f - (2.0f * 3.14159265f * 5.0f / sr);
            }
            reset_state(ctx);
            *(int *)pReplyData = 0;
            return 0;

        case EFFECT_CMD_GET_CONFIG:
            if (pReplyData == nullptr || replySize == nullptr || *replySize != sizeof(effect_config_t)) {
                return -EINVAL;
            }
            *(effect_config_t *)pReplyData = ctx->config;
            return 0;

        case EFFECT_CMD_RESET:
            reset_state(ctx);
            return 0;

        case EFFECT_CMD_ENABLE:
            if (pReplyData == nullptr || replySize == nullptr || *replySize != sizeof(int)) {
                return -EINVAL;
            }
            ctx->enabled = true;
            *(int *)pReplyData = 0;
            return 0;

        case EFFECT_CMD_DISABLE:
            if (pReplyData == nullptr || replySize == nullptr || *replySize != sizeof(int)) {
                return -EINVAL;
            }
            ctx->enabled = false;
            *(int *)pReplyData = 0;
            return 0;

        case EFFECT_CMD_SET_PARAM:
        case EFFECT_CMD_GET_PARAM:
        case EFFECT_CMD_SET_DEVICE:
        case EFFECT_CMD_SET_VOLUME:
        case EFFECT_CMD_SET_AUDIO_MODE:
            if (pReplyData != nullptr && replySize != nullptr && *replySize >= sizeof(int)) {
                *(int *)pReplyData = 0;
            }
            return 0;

        default:
            return -EINVAL;
    }
}

static int EvenHarmonics_getDescriptor(effect_handle_t self,
                                       effect_descriptor_t *pDescriptor) {
    if (self == nullptr || pDescriptor == nullptr) return -EINVAL;
    *pDescriptor = gDescriptor;
    return 0;
}

static const struct effect_interface_s gInterface = {
    EvenHarmonics_process,
    EvenHarmonics_command,
    EvenHarmonics_getDescriptor,
    nullptr
};

static int EvenHarmonicsLib_Create(const effect_uuid_t *uuid,
                                   int32_t sessionId,
                                   int32_t ioId,
                                   effect_handle_t *pHandle) {
    (void)sessionId;
    (void)ioId;
    if (uuid == nullptr || pHandle == nullptr) return -EINVAL;
    if (memcmp(uuid, &EFFECT_IMPL_EVEN_HARMONICS, sizeof(effect_uuid_t)) != 0) {
        return -EINVAL;
    }

    EvenHarmonicsContext *ctx = (EvenHarmonicsContext *)calloc(1, sizeof(EvenHarmonicsContext));
    if (ctx == nullptr) return -ENOMEM;

    ctx->itfe = &gInterface;
    // Start active immediately upon creation in global session 0
    ctx->enabled = true;
    configure_defaults(ctx);
    reset_state(ctx);

    *pHandle = (effect_handle_t)ctx;
    return 0;
}

static int EvenHarmonicsLib_Release(effect_handle_t handle) {
    EvenHarmonicsContext *ctx = (EvenHarmonicsContext *)handle;
    if (ctx == nullptr) return -EINVAL;
    free(ctx);
    return 0;
}

static int EvenHarmonicsLib_GetDescriptor(const effect_uuid_t *uuid,
                                          effect_descriptor_t *pDescriptor) {
    if (uuid == nullptr || pDescriptor == nullptr) return -EINVAL;
    if (memcmp(uuid, &EFFECT_IMPL_EVEN_HARMONICS, sizeof(effect_uuid_t)) != 0) {
        return -EINVAL;
    }
    *pDescriptor = gDescriptor;
    return 0;
}

extern "C" __attribute__((visibility("default")))
audio_effect_library_t AUDIO_EFFECT_LIBRARY_INFO_SYM = {
    .tag = AUDIO_EFFECT_LIBRARY_TAG,
    .version = EFFECT_LIBRARY_API_VERSION,
    .name = "EvenHarmonics 2nd-Order Library",
    .implementor = "CustomDSP",
    .create_effect = EvenHarmonicsLib_Create,
    .release_effect = EvenHarmonicsLib_Release,
    .get_descriptor = EvenHarmonicsLib_GetDescriptor,
};
