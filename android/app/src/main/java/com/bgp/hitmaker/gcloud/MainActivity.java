package com.bgp.hitmaker.gcloud;

import android.app.Activity;
import android.app.AlertDialog;
import android.media.AudioAttributes;
import android.content.Intent;
import android.content.res.ColorStateList;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.media.MediaPlayer;
import android.net.Uri;
import android.os.Bundle;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.View;
import android.view.ViewGroup;
import android.text.TextUtils;
import android.view.WindowManager;
import android.widget.ArrayAdapter;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.SeekBar;
import android.widget.Spinner;
import android.widget.TextView;
import android.widget.AdapterView;
import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.List;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

public final class MainActivity extends Activity {
    private static final String INSTALLING = "Installing sounds in the background. Built-in sounds are ready.";
    private static final int BG = 0xff101214, PANEL = 0xff23272c, GOLD = 0xffffbd70, INK = 0xfffafafa;
    private static final int DRUMS=0, HATS=1, SYNTH=7, STARTERS=8, SAMPLER=9, FX=10;
    private static final int OPEN=100, SAVE_MIDI=101, SAVE_WAV=102, PADS=8;
    private static final String[] MODES={"Drum Machine","Hi Hat Maker","MIDI Generator","Melody Generator",
        "Chords","Arp","Bassline 808","Synthesizer","Song Starters","Sampler","FX Generator"};
    private static final String[] KEYS={"C","C♯","D","E♭","E","F","F♯","G","A♭","A","B♭","B"};
    private final ExecutorService worker=Executors.newSingleThreadExecutor();
    private final ExecutorService installer=Executors.newSingleThreadExecutor();
    private final Button[] slicePads=new Button[PADS];
    private final int[] edges=new int[PADS+1];
    private Spinner mode, genre, key, preset, kitMenu;
    private TextView status, bpmLabel;
    private SeekBar drive, echo, room;
    private LinearLayout musical, sampleControls, fxControls, pads;
    private Timeline timeline;
    private MediaPlayer player;
    private File playingFile;
    private int revision, bpm=94, seed, currentMode;
    private float volume=.78f;
    private File factoryRoot;
    private List<File> kits=java.util.Collections.emptyList();
    private WaveTools.Audio sample;
    private Take take, exportTake;

    private static final class Take {
        final int mode, genre, tempo, key, preset, seed;
        final String kit;
        final int[] notes;
        Take(int mode,int genre,int tempo,int key,int preset,int seed,String kit) {
            this.mode=mode; this.genre=genre; this.tempo=tempo; this.key=key;
            this.preset=preset; this.seed=seed; this.kit=kit;
            notes=NativeEngine.events(mode,genre,tempo,key,preset,seed);
        }
        boolean write(File file, boolean audio) {
            return NativeEngine.write(file.getAbsolutePath(),audio,mode,genre,tempo,key,preset,seed,kit);
        }
    }

    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        getWindow().setFlags(WindowManager.LayoutParams.FLAG_FULLSCREEN,WindowManager.LayoutParams.FLAG_FULLSCREEN);
        getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
            | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY);
        setVolumeControlStream(android.media.AudioManager.STREAM_MUSIC);
        buildLayout();
        generate(false);
        status.setText(INSTALLING);
        installer.execute(() -> {
            try {
                final File installed=FactoryContent.install(this);
                final List<File> library=FactoryContent.kits(installed);
                runOnUiThread(() -> {
                    if (isDestroyed()) return;
                    factoryRoot=installed;
                    kits=library;
                    final ArrayList<String> names=new ArrayList<>();
                    for (File dir:kits) names.add(dir.getName());
                    names.add(0,"Auto · genre kit");
                    attach(kitMenu,names.toArray(new String[0]));
                    if (INSTALLING.contentEquals(status.getText())) status.setText("Factory sounds ready · "+kits.size()+" drum kits");
                });
            } catch (IOException error) {
                runOnUiThread(() -> status.setText(error.getMessage()));
            }
        });
    }

    private int dp(float value) { return Math.round(value*getResources().getDisplayMetrics().density); }

    private GradientDrawable face(int color, int rim, float radius) {
        final GradientDrawable shape=new GradientDrawable(GradientDrawable.Orientation.TOP_BOTTOM,
            new int[]{color,0xff100e0d});
        shape.setCornerRadius(dp(radius));
        shape.setStroke(dp(1),rim);
        return shape;
    }

    private LinearLayout row() {
        final LinearLayout row=new LinearLayout(this);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setGravity(Gravity.CENTER_VERTICAL);
        return row;
    }

    private TextView label(String text,float size) {
        final TextView view=new TextView(this);
        view.setText(text);
        view.setTextSize(size);
        view.setTextColor(INK);
        return view;
    }

    private Button button(String title,Runnable action) {
        final Button b=new Button(this);
        b.setText(title);
        b.setAllCaps(false);
        b.setTextColor(INK);
        b.setTextSize(16);
        b.setTypeface(Typeface.DEFAULT,Typeface.BOLD);
        b.setPadding(dp(6),0,dp(6),0);
        b.setBackgroundTintList(new ColorStateList(new int[][]{{android.R.attr.state_focused},{}},
            new int[]{0xff8e4b22,0xff353b42}));
        b.setOnClickListener(v -> action.run());
        return b;
    }

    private void weighted(LinearLayout parent,View view) {
        final LinearLayout.LayoutParams size=new LinearLayout.LayoutParams(0,dp(52),1);
        size.setMargins(dp(3),0,dp(3),0);
        parent.addView(view,size);
    }

    private void attach(Spinner view,String[] values) {
        final ArrayAdapter<String> adapter=new ArrayAdapter<String>(this,android.R.layout.simple_spinner_item,values) {
            @Override public View getView(int position,View reusable,ViewGroup parent) {
                final TextView item=(TextView)super.getView(position,reusable,parent);
                item.setTextColor(INK);
                item.setTextSize(17);
                item.setSingleLine(true);
                item.setEllipsize(TextUtils.TruncateAt.END);
                item.setPadding(dp(8),0,0,0);
                return item;
            }
        };
        adapter.setDropDownViewResource(android.R.layout.simple_spinner_dropdown_item);
        view.setAdapter(adapter);
    }

    private Spinner spinner(String caption,String[] choices) {
        final Spinner view=new Spinner(this);
        view.setContentDescription(caption);
        view.setBackgroundTintList(ColorStateList.valueOf(GOLD));
        attach(view,choices);
        return view;
    }

    private void onSelection(Spinner view,Runnable action) {
        view.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener() {
            @Override public void onItemSelected(AdapterView<?> parent,View selected,int index,long id) { action.run(); }
            @Override public void onNothingSelected(AdapterView<?> parent) {}
        });
    }

    private SeekBar dial(String name,int initial) {
        final SeekBar bar=new SeekBar(this);
        bar.setContentDescription(name);
        bar.setMax(100);
        bar.setProgress(initial);
        bar.setProgressTintList(ColorStateList.valueOf(0xffe79749));
        return bar;
    }

    private void buildLayout() {
        final LinearLayout shell=new LinearLayout(this);
        shell.setOrientation(LinearLayout.VERTICAL);
        shell.setPadding(dp(16),dp(8),dp(16),dp(6));
        shell.setBackgroundColor(BG);
        final LinearLayout top=row();
        final TextView brand=label("HITMAKER",19);
        brand.setTextColor(GOLD);
        brand.setTypeface(Typeface.DEFAULT,Typeface.BOLD);
        top.addView(brand);
        mode=spinner("Tool",MODES);
        top.addView(mode,new LinearLayout.LayoutParams(0,dp(52),3));
        bpmLabel=label("94 BPM",16);
        bpmLabel.setGravity(Gravity.CENTER);
        top.addView(button("−",() -> changeTempo(-1)),new LinearLayout.LayoutParams(dp(48),dp(52)));
        top.addView(bpmLabel,new LinearLayout.LayoutParams(dp(77),dp(52)));
        top.addView(button("+",() -> changeTempo(1)),new LinearLayout.LayoutParams(dp(48),dp(52)));
        final SeekBar output=dial("Output volume",78);
        output.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override public void onProgressChanged(SeekBar control,int progress,boolean byUser) {
                volume=progress/100f;
                if (player!=null) player.setVolume(volume,volume);
            }
            @Override public void onStartTrackingTouch(SeekBar control) {}
            @Override public void onStopTrackingTouch(SeekBar control) {}
        });
        top.addView(label("Output",13));
        weighted(top,output);
        shell.addView(top);

        final LinearLayout desk=new LinearLayout(this);
        desk.setOrientation(LinearLayout.VERTICAL);
        musical=row();
        genre=spinner("Genre",NativeEngine.genres());
        key=spinner("Key",KEYS);
        preset=spinner("Sound preset",NativeEngine.presets());
        kitMenu=spinner("Drum kit",new String[]{"Built-in drum tone"});
        weighted(musical,genre);
        weighted(musical,key);
        weighted(musical,preset);
        weighted(musical,kitMenu);
        desk.addView(musical);

        sampleControls=row();
        weighted(sampleControls,button("Open WAV",this::chooseWave));
        weighted(sampleControls,button("Factory sounds",this::chooseFactorySound));
        desk.addView(sampleControls);
        fxControls=row();
        drive=dial("Drive",22); echo=dial("Echo",28); room=dial("Space",16);
        addPedal(drive,0xff70342e);
        addPedal(echo,0xff21555a);
        addPedal(room,0xff654578);
        desk.addView(fxControls,new LinearLayout.LayoutParams(-1,0,1));
        timeline=new Timeline();
        timeline.setBackground(face(0xff171411,0xff62503f,7));
        desk.addView(timeline,new LinearLayout.LayoutParams(-1,0,1));
        pads=row();
        for (int i=0;i<PADS;++i) {
            final int slot=i;
            slicePads[i]=button("Chop "+(i+1),() -> playPad(slot));
            slicePads[i].setBackgroundTintList(new ColorStateList(
                new int[][]{{android.R.attr.state_focused},{}},new int[]{0xff24696c,0xff214c55}));
            weighted(pads,slicePads[i]);
        }
        desk.addView(pads);
        shell.addView(desk,new LinearLayout.LayoutParams(-1,0,1));

        final LinearLayout transport=row();
        final Button generate=button("Generate",() -> generate(true));
        generate.setTextColor(0xff20150c);
        generate.setBackgroundTintList(new ColorStateList(new int[][]{{android.R.attr.state_focused},{}},
            new int[]{0xffffdfa7,GOLD}));
        weighted(transport,generate);
        weighted(transport,button("Play",this::play));
        weighted(transport,button("Stop",this::stopPlayback));
        weighted(transport,button("Save MIDI",() -> beginSave(false)));
        weighted(transport,button("Save WAV",() -> beginSave(true)));
        shell.addView(transport);
        status=label("",16);
        status.setMaxLines(2);
        shell.addView(status,new LinearLayout.LayoutParams(-1,-2));
        setContentView(shell);
        onSelection(mode,this::showMode);
        onSelection(genre,() -> {
            bpm=NativeEngine.defaultTempo(genre.getSelectedItemPosition());
            updateTempo();
        });
    }

    private void addPedal(SeekBar control,int color) {
        final LinearLayout pedal=new LinearLayout(this);
        pedal.setOrientation(LinearLayout.VERTICAL);
        pedal.setGravity(Gravity.CENTER);
        pedal.setPadding(dp(10),dp(8),dp(10),dp(8));
        pedal.setBackground(face(color,0xff9a8f8f,10));
        final TextView name=label(control.getContentDescription().toString(),23);
        name.setTypeface(Typeface.DEFAULT,Typeface.BOLD);
        pedal.addView(name);
        final TextView amount=label(control.getProgress()+"%",18);
        pedal.addView(amount);
        pedal.addView(control,new LinearLayout.LayoutParams(-1,dp(48)));
        control.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override public void onProgressChanged(SeekBar bar,int value,boolean fromUser) {
                amount.setText(value+"%");
            }
            @Override public void onStartTrackingTouch(SeekBar bar) {}
            @Override public void onStopTrackingTouch(SeekBar bar) {}
        });
        final LinearLayout.LayoutParams size=new LinearLayout.LayoutParams(0,-1,1);
        size.setMargins(dp(4),dp(4),dp(4),dp(4));
        fxControls.addView(pedal,size);
    }

    private void showMode() {
        final int selected=Math.max(0,mode.getSelectedItemPosition());
        if (currentMode!=selected) {
            stop();
            status.setText(selected<SAMPLER ? "Ready · Generate or Play" : "Ready · Choose a sound");
        }
        currentMode=selected;
        final boolean hasNotes=currentMode < SAMPLER;
        musical.setVisibility(hasNotes ? View.VISIBLE : View.GONE);
        preset.setVisibility(currentMode==SYNTH || currentMode==STARTERS ? View.VISIBLE : View.GONE);
        kitMenu.setVisibility(currentMode==DRUMS || currentMode==HATS ? View.VISIBLE : View.GONE);
        sampleControls.setVisibility(hasNotes ? View.GONE : View.VISIBLE);
        pads.setVisibility(currentMode==SAMPLER ? View.VISIBLE : View.GONE);
        fxControls.setVisibility(currentMode==FX ? View.VISIBLE : View.GONE);
        timeline.setVisibility(currentMode==FX ? View.GONE : View.VISIBLE);
        timeline.invalidate();
    }

    private void changeTempo(int amount) {
        bpm=Math.max(40,Math.min(240,bpm+amount));
        updateTempo();
    }

    private void updateTempo() { bpmLabel.setText(bpm+" BPM"); }

    private String kitPath() {
        if (kits.isEmpty()) return "";
        final int index=kitMenu.getSelectedItemPosition()-1;
        if (index>=0 && index<kits.size()) return kits.get(index).getAbsolutePath();
        final String prefix=String.format(java.util.Locale.ROOT,"%02d ",Math.max(1,genre.getSelectedItemPosition()+1));
        for (File folder:kits)
            if (folder.getParentFile().getName().startsWith(prefix)) return folder.getAbsolutePath();
        return kits.get(0).getAbsolutePath();
    }

    private void generate(boolean audition) {
        stop();
        if (currentMode==SAMPLER) {
            if (sample==null) { status.setText("Open a WAV or choose a factory sound first."); return; }
            slice();
            if (audition) play();
            return;
        }
        if (currentMode==FX) {
            drive.setProgress(13+(int)(Math.random()*48));
            echo.setProgress(18+(int)(Math.random()*42));
            room.setProgress(8+(int)(Math.random()*35));
            status.setText("New Drive, Echo and Space settings");
            if (audition && (sample!=null || take!=null)) play();
            return;
        }
        take=new Take(currentMode,Math.max(0,genre.getSelectedItemPosition()),bpm,
            Math.max(0,key.getSelectedItemPosition()),Math.max(0,preset.getSelectedItemPosition()),++seed,kitPath());
        timeline.invalidate();
        status.setText(take.notes.length/5+" notes · "+take.tempo+" BPM");
        if (audition) play();
    }

    private void chooseWave() {
        final Intent pick=new Intent(Intent.ACTION_OPEN_DOCUMENT);
        pick.setType("audio/*");
        pick.addCategory(Intent.CATEGORY_OPENABLE);
        startActivityForResult(pick,OPEN);
    }

    private void chooseFactorySound() {
        if (factoryRoot==null) { status.setText("Factory content is still installing."); return; }
        final ArrayList<File> choices=new ArrayList<>();
        final String kit=kitPath();
        if (!kit.isEmpty()) for (File sound:FactoryContent.children(new File(kit)))
            if (sound.getName().endsWith(".wav")) choices.add(sound);
        for (File instrument:FactoryContent.children(new File(factoryRoot,"Sounds/Recorded Instruments")))
            for (File hit:FactoryContent.children(instrument)) {
                if (!hit.getName().endsWith(".wav")) continue;
                choices.add(hit);
                break;
            }
        if (choices.isEmpty()) { status.setText("No factory WAVs found."); return; }
        final String[] names=new String[choices.size()];
        for (int i=0;i<names.length;++i) {
            final File file=choices.get(i);
            names[i]=file.getParentFile().getName()+" · "+file.getName();
        }
        new AlertDialog.Builder(this).setTitle("Factory sounds").setItems(names,(dialog,which) ->
            loadWave(Uri.fromFile(choices.get(which)))).show();
    }

    private void loadWave(Uri uri) {
        stop();
        final int request=revision;
        worker.execute(() -> {
            try (InputStream input=getContentResolver().openInputStream(uri)) {
                if (input==null) throw new IOException("Couldn't open the selected file.");
                final WaveTools.Audio sound=WaveTools.read(input);
                runOnUiThread(() -> {
                    if (isDestroyed() || request!=revision) return;
                    sample=sound;
                    slice();
                });
            } catch (IOException error) { notifyError(request,error); }
        });
    }

    private void slice() {
        for (int i=0;i<=PADS;++i) edges[i]=sample.frames()*i/PADS;
        timeline.invalidate();
        status.setText(currentMode==SAMPLER ? "8 slices assigned to pads" : "WAV ready for FX preview");
    }

    private void playPad(int slot) {
        if (sample==null) return;
        final WaveTools.Audio source=sample;
        final int from=edges[slot],to=edges[slot+1];
        slicePads[slot].requestFocus();
        render(file -> WaveTools.write(file,source,from,to),false);
    }

    private void play() {
        if (currentMode==SAMPLER) {
            if (sample==null) { status.setText("Choose a WAV first."); return; }
            final WaveTools.Audio sound=sample;
            render(file -> WaveTools.write(file,sound,0,sound.frames()),false);
            return;
        }
        if (currentMode==FX) {
            render(fxWriter(),false);
            return;
        }
        if (take==null || take.mode!=currentMode) generate(false);
        if (currentMode==DRUMS || currentMode==HATS) {
            final String selectedKit=kitPath();
            if (!take.kit.equals(selectedKit))
                take=new Take(take.mode,take.genre,take.tempo,take.key,take.preset,take.seed,selectedKit);
        }
        final Take selected=take;
        render(file -> writeTake(selected,file,true),true);
    }

    private interface Writer { void write(File file) throws IOException; }

    private Writer fxWriter() {
        final int dirt=drive.getProgress(), delay=echo.getProgress(), space=room.getProgress(), tempo=bpm;
        final WaveTools.Audio imported=sample;
        final Take pattern=take;
        return file -> {
            WaveTools.Audio source=imported;
            if (source==null && pattern!=null) {
                writeTake(pattern,file,true);
                try (FileInputStream input=new FileInputStream(file)) { source=WaveTools.read(input); }
            }
            if (source==null) throw new IOException("Open a WAV or generate a pattern first.");
            final WaveTools.Audio processed=WaveTools.pedals(source,dirt,delay,space,tempo);
            WaveTools.write(file,processed,0,processed.frames());
        };
    }

    private void writeTake(Take selected,File file,boolean audio) throws IOException {
        if (selected==null || !selected.write(file,audio)) throw new IOException("Generate a pattern first.");
    }

    private void render(Writer writer,boolean loop) {
        stop();
        final int request=revision;
        status.setText("Preparing playback…");
        worker.execute(() -> {
            File file=null;
            try {
                file=File.createTempFile("hitmaker-preview-", ".wav",getCacheDir());
                writer.write(file);
                final File ready=file;
                runOnUiThread(() -> startPlayer(ready,request,loop));
            } catch (IOException error) {
                if (file!=null) file.delete();
                notifyError(request,error);
            }
        });
    }

    private void startPlayer(File file,int request,boolean loop) {
        if (isDestroyed() || request!=revision) { file.delete(); return; }
        try (FileInputStream source=new FileInputStream(file)) {
            player=new MediaPlayer();
            playingFile=file;
            player.setAudioAttributes(new AudioAttributes.Builder()
                .setUsage(AudioAttributes.USAGE_MEDIA)
                .setContentType(AudioAttributes.CONTENT_TYPE_MUSIC)
                .build());
            player.setDataSource(source.getFD());
            player.setLooping(loop);
            player.setVolume(volume,volume);
            player.setOnPreparedListener(ready -> {
                if (ready!=player) return;
                ready.start();
                status.postDelayed(() -> {
                    if (ready!=player) return;
                    if (ready.isPlaying() && ready.getCurrentPosition()>0)
                        status.setText("Playing "+MODES[currentMode]);
                    else {
                        stop();
                        status.setText("Audio did not advance. Press Play to retry.");
                    }
                },450);
            });
            player.setOnCompletionListener(ready -> { if (ready==player) stopPlayback(); });
            player.setOnErrorListener((mp,what,extra) -> {
                if (mp==player) {
                    stop();
                    status.setText("Audio playback could not start.");
                }
                return true;
            });
            player.prepareAsync();
        } catch (IOException | RuntimeException error) {
            stop();
            status.setText("Audio playback could not start.");
        }
    }

    private void stopPlayback() {
        stop();
        status.setText("Stopped");
    }

    private void stop() {
        ++revision;
        if (player!=null) { player.release(); player=null; }
        if (playingFile!=null) { playingFile.delete(); playingFile=null; }
    }

    private void notifyError(int request,Exception error) {
        runOnUiThread(() -> {
            if (!isDestroyed() && revision==request) status.setText(error.getMessage());
        });
    }

    private void beginSave(boolean audio) {
        if (!audio && (currentMode>=SAMPLER || take==null || take.mode!=currentMode)) {
            status.setText("Generate a MIDI pattern before saving.");
            return;
        }
        exportTake=take;
        final Intent save=new Intent(Intent.ACTION_CREATE_DOCUMENT);
        save.addCategory(Intent.CATEGORY_OPENABLE);
        save.setType(audio ? "audio/wav" : "audio/midi");
        save.putExtra(Intent.EXTRA_TITLE,"HITMAKER."+(audio ? "wav" : "mid"));
        startActivityForResult(save,audio ? SAVE_WAV : SAVE_MIDI);
    }

    @Override protected void onActivityResult(int request,int result,Intent data) {
        super.onActivityResult(request,result,data);
        if (result!=RESULT_OK || data==null || data.getData()==null) return;
        final Uri uri=data.getData();
        if (request==OPEN) { loadWave(uri); return; }
        final boolean audio=request==SAVE_WAV;
        final Take selected=exportTake;
        final WaveTools.Audio sound=sample;
        final Writer writer=currentMode==FX && audio ? fxWriter()
            : currentMode==SAMPLER && audio && sound!=null ? file -> WaveTools.write(file,sound,0,sound.frames())
            : file -> writeTake(selected,file,audio);
        worker.execute(() -> {
            File temp=null;
            try {
                temp=File.createTempFile("hitmaker-export-",audio ? ".wav" : ".mid",getCacheDir());
                writer.write(temp);
                try (InputStream input=new FileInputStream(temp); OutputStream output=getContentResolver().openOutputStream(uri)) {
                    if (output==null) throw new IOException("Can't open the destination file.");
                    final byte[] buffer=new byte[65536];
                    for (int n;(n=input.read(buffer))!=-1;) output.write(buffer,0,n);
                }
                runOnUiThread(() -> status.setText(audio ? "WAV saved" : "MIDI saved"));
            } catch (IOException error) { runOnUiThread(() -> status.setText(error.getMessage())); }
            finally { if (temp!=null) temp.delete(); }
        });
    }

    @Override public boolean dispatchKeyEvent(KeyEvent event) {
        final int code=event.getKeyCode();
        if (event.getAction()==KeyEvent.ACTION_DOWN && event.getRepeatCount()==0) {
            if (code==KeyEvent.KEYCODE_BUTTON_A) { generate(true); return true; }
            if (code==KeyEvent.KEYCODE_BUTTON_START || code==KeyEvent.KEYCODE_BUTTON_X) { play(); return true; }
            if (code==KeyEvent.KEYCODE_BUTTON_B) { stopPlayback(); return true; }
            if (code==KeyEvent.KEYCODE_BUTTON_L1 || code==KeyEvent.KEYCODE_BUTTON_R1) {
                final int offset=code==KeyEvent.KEYCODE_BUTTON_L1 ? -1 : 1;
                mode.setSelection(Math.floorMod(currentMode+offset,MODES.length));
                return true;
            }
        }
        return super.dispatchKeyEvent(event);
    }

    @Override protected void onPause() { stop(); super.onPause(); }
    @Override protected void onDestroy() { worker.shutdown(); installer.shutdown(); super.onDestroy(); }

    private final class Timeline extends View {
        private final Paint pen=new Paint(Paint.ANTI_ALIAS_FLAG);
        Timeline() { super(MainActivity.this); setContentDescription("Pattern timeline or sample waveform"); }

        @Override protected void onDraw(Canvas canvas) {
            final float left=dp(12), top=dp(25), width=getWidth()-left*2, height=getHeight()-top-dp(14);
            if (width<=0 || height<=0) return;
            final boolean waves=currentMode>=SAMPLER;
            final int columns=waves && currentMode==SAMPLER ? PADS : 16;
            pen.setTextSize(dp(15));
            for (int i=0;i<=columns;++i) {
                final float x=left+i*width/columns;
                pen.setColor(i%4==0 ? 0xff8a8f96 : 0xff494e54);
                canvas.drawLine(x,top,x,top+height,pen);
                if (i<columns && (waves || i%4==0)) {
                    pen.setColor(GOLD);
                    canvas.drawText(String.valueOf(waves ? i+1 : i/4+1),x+dp(4),top-dp(4),pen);
                }
            }
            if (waves && sample!=null) {
                pen.setColor(0xff8fe0f8);
                final int samples=Math.min(sample.frames(),Math.max(1,(int)width));
                final float mid=top+height/2;
                for (int i=0;i<samples;++i) {
                    int peak=0;
                    final int begin=i*sample.frames()/samples;
                    final int end=(i+1)*sample.frames()/samples;
                    for (int f=begin;f<end;++f) peak=Math.max(peak,Math.abs((int)sample.pcm[f*sample.channels]));
                    final float x=left+width*i/samples;
                    final float amp=peak/32768f*height*.48f;
                    canvas.drawLine(x,mid-amp,x,mid+amp,pen);
                }
            } else if (!waves && take!=null && take.mode==currentMode && take.notes.length>0) {
                int min=127,max=0;
                for (int i=2;i<take.notes.length;i+=5) {
                    min=Math.min(min,take.notes[i]); max=Math.max(max,take.notes[i]);
                }
                final float lane=height/Math.max(9,max-min+3);
                for (int i=0;i<take.notes.length;i+=5) {
                    final float x=left+take.notes[i]*width/7680;
                    final float y=top+(max-take.notes[i+2]+1)*lane;
                    final float length=Math.max(dp(3),take.notes[i+1]*width/7680);
                    pen.setColor(take.notes[i+4]==0 ? 0xffff8a83 :
                        take.notes[i+4]==1 ? 0xffffc675 : 0xff8fe0f8);
                    canvas.drawRoundRect(x,y,Math.min(left+width,x+length),y+Math.max(2,lane-1),2,2,pen);
                }
            } else {
                pen.setColor(INK);
                canvas.drawText(waves ? "Load a sound to chop into eight pads" : "Press Generate",left+dp(8),top+dp(22),pen);
            }
        }
    }
}
