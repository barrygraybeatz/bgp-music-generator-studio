package com.bgp.hitmaker.gcloud;

import java.io.BufferedOutputStream;
import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;

final class WaveTools {
    private static final int LIMIT = 32 * 1024 * 1024;

    static final class Audio {
        final int channels;
        final int rate;
        final short[] pcm;

        Audio(int channels, int rate, short[] pcm) {
            this.channels = channels;
            this.rate = rate;
            this.pcm = pcm;
        }

        int frames() { return pcm.length / channels; }
    }

    static Audio read(InputStream stream) throws IOException {
        final ByteArrayOutputStream incoming = new ByteArrayOutputStream();
        final byte[] buffer = new byte[65536];
        for (int read; (read = stream.read(buffer)) != -1;) {
            if (incoming.size() + read > LIMIT) throw new IOException("Choose a WAV under 32 MB.");
            incoming.write(buffer, 0, read);
        }
        final byte[] bytes = incoming.toByteArray();
        if (bytes.length < 44 || bytes.length > LIMIT) throw new IOException("Choose a WAV under 32 MB.");
        final ByteBuffer data = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN);
        if (data.getInt(0) != 0x46464952 || data.getInt(8) != 0x45564157) throw new IOException("Choose a PCM WAV file.");
        int format = 0, channels = 0, rate = 0, bits = 0, offset = -1, length = 0;
        for (int pos = 12; pos <= bytes.length - 8;) {
            final int name = data.getInt(pos);
            final int size = data.getInt(pos + 4);
            final int start = pos + 8;
            if (size < 0 || size > bytes.length - start) throw new IOException("The WAV is incomplete.");
            if (name == 0x20746d66 && size >= 16) {
                format = data.getShort(start) & 65535;
                channels = data.getShort(start + 2) & 65535;
                rate = data.getInt(start + 4);
                bits = data.getShort(start + 14) & 65535;
                if (format == 65534 && size >= 40) format = data.getShort(start + 24) & 65535;
            }
            if (name == 0x61746164 && offset < 0) {
                offset = start;
                length = size;
            }
            pos = start + size + (size & 1);
        }
        final boolean integer = format == 1 && (bits == 8 || bits == 16 || bits == 24 || bits == 32);
        if (offset < 0 || channels < 1 || channels > 2 || rate < 8000 || rate > 192000
                || (!integer && !(format == 3 && bits == 32))) throw new IOException("Use a mono or stereo PCM WAV.");
        final int stride = bits / 8;
        final int count = length / stride / channels * channels;
        if (count == 0) throw new IOException("The WAV has no audio.");
        final short[] frames = new short[count];
        for (int i = 0; i < count; ++i) {
            final int pos = offset + i * stride;
            if (format == 3) frames[i] = clamp(data.getFloat(pos));
            else if (bits == 8) frames[i] = (short) (((bytes[pos] & 255) - 128) << 8);
            else frames[i] = data.getShort(pos + stride - 2);
        }
        return new Audio(channels, rate, frames);
    }

    static void write(File file, Audio sound, int first, int last) throws IOException {
        final int frames = last - first;
        final int bytes = frames * sound.channels * 2;
        final ByteBuffer header = ByteBuffer.allocate(44).order(ByteOrder.LITTLE_ENDIAN);
        header.putInt(0x46464952).putInt(36 + bytes).putInt(0x45564157);
        header.putInt(0x20746d66).putInt(16).putShort((short) 1).putShort((short) sound.channels);
        header.putInt(sound.rate).putInt(sound.rate * sound.channels * 2).putShort((short) (sound.channels * 2));
        header.putShort((short) 16).putInt(0x61746164).putInt(bytes);
        try (BufferedOutputStream out = new BufferedOutputStream(new FileOutputStream(file))) {
            out.write(header.array());
            for (int i = first * sound.channels; i < last * sound.channels; ++i) {
                final int frame = i / sound.channels - first;
                final double fade = Math.min(1.0, Math.min(frame, frames - frame - 1) / 36.0);
                final int value = (int) (sound.pcm[i] * fade);
                out.write(value & 255);
                out.write((value >>> 8) & 255);
            }
        }
    }

    static Audio pedals(Audio sound, int drive, int echo, int space, int bpm) {
        final short[] processed = new short[sound.pcm.length];
        final int quarter = Math.max(1, sound.rate * 60 / bpm);
        final int[] taps = {quarter * 3 / 4, sound.rate * 29 / 1000, sound.rate * 47 / 1000, sound.rate * 71 / 1000};
        final double gain = 1 + drive * .035;
        for (int frame = 0; frame < sound.frames(); ++frame) for (int channel = 0; channel < sound.channels; ++channel) {
            final int position = frame * sound.channels + channel;
            final double dry = sound.pcm[position] / 32768.0;
            double mixed = drive == 0 ? dry : Math.tanh(dry * gain) / Math.sqrt(gain);
            if (echo > 0 && frame >= taps[0]) mixed += processed[position - taps[0] * sound.channels] / 32768.0 * echo * .006;
            for (int i = 1; i < taps.length; ++i) {
                if (space > 0 && frame >= taps[i]) mixed += sound.pcm[position - taps[i] * sound.channels] / 32768.0 * space * (.0025 / i);
            }
            processed[position] = clamp(mixed);
        }
        return new Audio(sound.channels, sound.rate, processed);
    }

    private static short clamp(double sample) {
        return (short) (Math.max(-1, Math.min(1, sample)) * 32767);
    }
}
