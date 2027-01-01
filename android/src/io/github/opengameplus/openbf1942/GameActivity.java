package io.github.opengameplus.openbf1942;

import android.content.Context;
import android.graphics.Matrix;
import android.view.MotionEvent;
import android.view.View;

import org.libsdl.app.SDLActivity;
import org.libsdl.app.SDLSurface;

// Starts the engine on the game's files in Android/data/<package>/files/game. Other options than the default level:
// am start -n io.github.opengameplus.openbf1942/.GameActivity --es args "Berlin --play 1" --ei height 720
public class GameActivity extends SDLActivity {
    @Override
    protected String[] getArguments() {
        String args = getIntent().getStringExtra("args");
        if (args == null) args = "El_Alamein --play 2";
        return (getExternalFilesDir(null) + "/game bf1942 " + args).split(" ");
    }

    // height: lines to draw, stretched over the screen by the system; without it as many as the screen has
    @Override
    protected SDLSurface createSDLSurface(Context context) {
        final int lines = getIntent().getIntExtra("height", 0);
        return new SDLSurface(context) {
            @Override
            protected void onMeasure(int w, int h) {  // the whole screen, whatever the size of the picture
                setMeasuredDimension(View.MeasureSpec.getSize(w), View.MeasureSpec.getSize(h));
            }

            @Override
            protected void onSizeChanged(int w, int h, int oldW, int oldH) {
                super.onSizeChanged(w, h, oldW, oldH);
                if (lines > 0 && w > h) getHolder().setFixedSize(w * lines / h, lines);
            }

            @Override
            public boolean onTouch(View v, MotionEvent event) {  // SDL takes the view for as large as the picture
                Matrix m = new Matrix();
                m.setScale(mWidth / getWidth(), mHeight / getHeight());
                event.transform(m);
                return super.onTouch(v, event);
            }
        };
    }

    @Override
    protected String getMainFunction() {
        return "main";  // not SDL_main: mapview.cpp has a plain main() everywhere
    }

    @Override
    protected void onDestroy() {
        super.onDestroy();
        System.exit(0);  // the engine's statics are for one run
    }
}
