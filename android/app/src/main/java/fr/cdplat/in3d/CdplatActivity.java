package fr.cdplat.in3d;

import org.libsdl.app.SDLActivity;

/**
 * Activité unique de l'application (EF-AND-12). Tout le fonctionnement est en C++ : cette classe
 * ne fait que choisir les bibliothèques natives à charger (EF-AND-03). SDL3 est liée
 * statiquement dans libmain.so ; seules la bibliothèque C++ partagée et libmain.so sont chargées.
 */
public class CdplatActivity extends SDLActivity {
    @Override
    protected String[] getLibraries() {
        return new String[] { "c++_shared", "main" };
    }
}
