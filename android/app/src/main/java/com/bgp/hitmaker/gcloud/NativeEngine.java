package com.bgp.hitmaker.gcloud;

final class NativeEngine {
    static { System.loadLibrary("hitmaker_handheld"); }
    static native String[] genres();
    static native String[] presets();
    static native int defaultTempo(int genre);
    static native int[] events(int mode, int genre, int bpm, int key, int preset, int seed);
    static native boolean write(String file, boolean audio, int mode, int genre,
                                int bpm, int key, int preset, int seed, String kitFolder);
}
