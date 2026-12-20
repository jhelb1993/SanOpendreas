package org.sanopendreas.game;

import java.io.File;
import org.libsdl.app.SDLActivity;

public final class Game extends SDLActivity {
    @Override protected String[] getLibraries() {
        return new String[]{"SDL2", "GL", "main"};
    }
    @Override protected String[] getArguments() {
        return new String[]{new File(getExternalFilesDir(null), "game").getAbsolutePath()};
    }
}
