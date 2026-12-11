SHIVAKVOX  -  voice / instrument to MIDI plugin for FL Studio (Windows, VST3)
===========================================================================

STEP 1 - Build the plugin file (about 10-15 minutes, done by GitHub, free)
 1. Make a new empty GitHub repository (or use the one you used for SHIVAKMAX).
 2. Upload ALL files from this zip to the repository (keep the folders: Source, .github).
    If the ".github" folder does not upload, click "Add file > Create new file",
    type the name  .github/workflows/build.yml  and paste the text of workflow-build.yml.
 3. Open the "Actions" tab. The "Build SHIVAKVOX" job starts by itself.
    (If it does not, click it, then "Run workflow".)
 4. When it has a green tick, open it and download the file "SHIVAKVOX-vst3" at the bottom.
 5. Unzip it. You get a folder named  SHIVAKVOX.vst3

STEP 2 - Put it in Windows
 Copy the whole SHIVAKVOX.vst3 folder to:
   C:\Program Files\Common Files\VST3\

STEP 3 - FL Studio
 1. Options > Manage plugins > "Find installed plugins" (make sure the VST3 folder is scanned).
 2. Load SHIVAKVOX on a MIXER INSERT (it is an effect, like your other insert plugins).
 3. Set that insert's input to your microphone.
 4. Press REC in the plugin and sing. Press it again to stop.
    (While it is open the plugin does not pass sound through - this is normal.)
 5. Check the notes, then drag "Drag MIDI to your track" onto a Piano roll / Playlist
    channel, or press "Save .mid".
 You can also press "Import audio" or drop a wav / mp3 file on the plugin window.

TABS
 Play vocal   - plays your take
 Play notes   - plays the detected notes with a synth
 Guitars      - plucked guitar sound (the MIDI file gets a guitar program)
 Drums        - 808 style drums; low notes = kick, then tom, snare, clap, hats
                (the MIDI file uses the drum channel)
 Play both    - your take and the notes together

NOTES
 * Tempo: "Use host tempo" follows FL Studio's tempo. Untick it to set your own.
 * Tuning: leave it "off" for the most exact match. "auto" only helps if you sing
   a little sharp or flat all the way through.
 * Made with JUCE. JUCE is free for personal use; if you sell the plugin you need a JUCE licence.
