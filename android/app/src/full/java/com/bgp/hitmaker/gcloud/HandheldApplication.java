package com.bgp.hitmaker.gcloud;

import com.rmsl.juce.JuceApp;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.nio.charset.StandardCharsets;

public final class HandheldApplication extends JuceApp {
    @Override public void onCreate() {
        super.onCreate();
        final File errorFile = new File(getFilesDir(), "factory-install-error.txt");
        errorFile.delete();
        new Thread(() -> {
            try {
                FactoryContent.install(this);
            } catch (IOException failure) {
                android.util.Log.e("HITMAKER", "Factory content installation failed", failure);
                try (FileOutputStream out = new FileOutputStream(errorFile)) {
                    out.write(String.valueOf(failure.getMessage()).getBytes(StandardCharsets.UTF_8));
                } catch (IOException markerFailure) {
                    android.util.Log.e("HITMAKER", "Couldn't report factory installation failure", markerFailure);
                }
            }
        }, "HITMAKER factory content").start();
    }
}
