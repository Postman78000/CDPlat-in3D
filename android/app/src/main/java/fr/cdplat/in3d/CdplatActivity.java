package fr.cdplat.in3d;

import android.Manifest;
import android.app.AlertDialog;
import android.content.DialogInterface;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.media.AudioManager;
import android.net.ConnectivityManager;
import android.net.Network;
import android.net.NetworkCapabilities;
import android.net.Uri;
import android.net.wifi.WifiInfo;
import android.net.wifi.WifiManager;
import android.os.Build;
import android.os.Environment;
import android.provider.DocumentsContract;
import android.provider.Settings;
import android.text.InputType;
import android.util.Patterns;
import android.view.View;
import android.widget.EditText;

import org.libsdl.app.SDLActivity;

/**
 * Activité unique de l'application (EF-AND-12). Tout le fonctionnement est en C++ : cette classe
 * choisit les bibliothèques natives à charger (EF-AND-03) et offre au code natif, par JNI, deux
 * services du système : l'état du réseau (EF-AND-48) et le sélecteur de dossier (EF-AND-37).
 * SDL3 est liée statiquement dans libmain.so ; seules la bibliothèque C++ partagée et libmain.so
 * sont chargées.
 */
public class CdplatActivity extends SDLActivity {
    private static final int REQUEST_TREE = 0x4344;
    private static final int REQUEST_ALL_FILES = 0x4345;
    private static final int REQUEST_READ = 0x4346;

    // Sélecteur de dossier : 0 repos, 1 en cours, 2 terminé (pickedPath vide : annulé)
    private static volatile int pickState = 0;
    private static volatile String pickedPath = "";

    @Override
    protected String[] getLibraries() {
        return new String[] { "c++_shared", "main" };
    }

    // ---- Réseau ------------------------------------------------------------------------------

    /** 0 hors ligne, 1 Wi-Fi, 2 Ethernet ou autre liaison (mobile, USB) */
    public int networkType() {
        try {
            ConnectivityManager cm = (ConnectivityManager) getSystemService(CONNECTIVITY_SERVICE);
            if (cm == null) {
                return 0;
            }
            Network network = cm.getActiveNetwork();
            if (network == null) {
                return 0;
            }
            NetworkCapabilities caps = cm.getNetworkCapabilities(network);
            if (caps == null || !caps.hasCapability(NetworkCapabilities.NET_CAPABILITY_INTERNET)) {
                return 0;
            }
            return caps.hasTransport(NetworkCapabilities.TRANSPORT_WIFI) ? 1 : 2;
        } catch (RuntimeException e) {
            return 0;
        }
    }

    /** Qualité du Wi-Fi de 0 à 100 ; -1 si inconnue */
    @SuppressWarnings("deprecation")
    public int wifiPercent() {
        try {
            WifiManager wm = (WifiManager) getApplicationContext().getSystemService(WIFI_SERVICE);
            if (wm == null) {
                return -1;
            }
            WifiInfo info = wm.getConnectionInfo();
            if (info == null || info.getRssi() == -127) {
                return -1;
            }
            return Math.max(0, Math.min(100, WifiManager.calculateSignalLevel(info.getRssi(), 101)));
        } catch (RuntimeException e) {
            return -1;
        }
    }

    // ---- Volume ------------------------------------------------------------------------------

    /** Volume du flux « musique » de 0 à 100 ; -1 si inconnu */
    public int mediaVolume() {
        try {
            AudioManager am = (AudioManager) getSystemService(AUDIO_SERVICE);
            if (am == null) {
                return -1;
            }
            int min = am.getStreamMinVolume(AudioManager.STREAM_MUSIC);
            int max = am.getStreamMaxVolume(AudioManager.STREAM_MUSIC);
            if (max <= min) {
                return -1;
            }
            int index = am.getStreamVolume(AudioManager.STREAM_MUSIC);
            return Math.round((index - min) * 100f / (max - min));
        } catch (RuntimeException e) {
            return -1;
        }
    }

    /** Règle le volume du flux « musique » (0 à 100), sans fenêtre du système */
    public void setMediaVolume(int percent) {
        try {
            AudioManager am = (AudioManager) getSystemService(AUDIO_SERVICE);
            if (am == null) {
                return;
            }
            int min = am.getStreamMinVolume(AudioManager.STREAM_MUSIC);
            int max = am.getStreamMaxVolume(AudioManager.STREAM_MUSIC);
            int index = min + Math.round((max - min) * percent / 100f);
            am.setStreamVolume(AudioManager.STREAM_MUSIC, index, 0);
        } catch (RuntimeException e) {
            // Mode « ne pas déranger » : le système refuse le réglage
        }
    }

    // ---- Adresse de contact (MusicBrainz) ---------------------------------------------------

    // 0 repos, 1 en cours, 2 terminé (contactResult vide : remis à plus tard)
    private static volatile int contactState = 0;
    private static volatile String contactResult = "";

    /** Boîte de dialogue demandant l'adresse e-mail ; ne se ferme que sur une adresse valide */
    public void startContactPrompt(final String title, final String message, final String hint,
                                   final String ok, final String cancel, final String invalid) {
        contactResult = "";
        contactState = 1;
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                final EditText input = new EditText(CdplatActivity.this);
                input.setInputType(InputType.TYPE_CLASS_TEXT
                                   | InputType.TYPE_TEXT_VARIATION_EMAIL_ADDRESS);
                input.setSingleLine(true);
                input.setHint(hint);
                final AlertDialog dialog = new AlertDialog.Builder(CdplatActivity.this)
                    .setTitle(title)
                    .setMessage(message)
                    .setView(input)
                    .setCancelable(false)
                    .setPositiveButton(ok, null)
                    .setNegativeButton(cancel, new DialogInterface.OnClickListener() {
                        @Override
                        public void onClick(DialogInterface d, int which) {
                            contactResult = "";
                            contactState = 2;
                        }
                    })
                    .create();
                dialog.setOnShowListener(new DialogInterface.OnShowListener() {
                    @Override
                    public void onShow(DialogInterface d) {
                        // Le bouton de validation ne ferme pas la boîte sur une adresse invalide
                        dialog.getButton(AlertDialog.BUTTON_POSITIVE)
                            .setOnClickListener(new View.OnClickListener() {
                                @Override
                                public void onClick(View v) {
                                    String text = input.getText().toString().trim();
                                    if (Patterns.EMAIL_ADDRESS.matcher(text).matches()) {
                                        contactResult = text;
                                        contactState = 2;
                                        dialog.dismiss();
                                    } else {
                                        input.setError(invalid);
                                    }
                                }
                            });
                    }
                });
                dialog.show();
            }
        });
    }

    /** 0 repos, 1 en cours, 2 terminé */
    public int contactPromptState() {
        return contactState;
    }

    /** Adresse saisie ; chaîne vide si remis à plus tard. Remet la boîte au repos */
    public String takeContactPromptResult() {
        String text = contactResult;
        contactResult = "";
        contactState = 0;
        return text;
    }

    // ---- Sélecteur de dossier ----------------------------------------------------------------

    /** Lance le choix d'un dossier : accès aux fichiers, puis sélecteur du système */
    public void startFolderPicker() {
        pickedPath = "";
        pickState = 1;
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                requestAccessThenPick();
            }
        });
    }

    /** 0 repos, 1 en cours, 2 terminé */
    public int folderPickerState() {
        return pickState;
    }

    /** Chemin choisi ; chaîne vide si annulé. Remet le sélecteur au repos */
    public String takeFolderPickerResult() {
        String path = pickedPath;
        pickedPath = "";
        pickState = 0;
        return path;
    }

    private boolean hasFileAccess() {
        if (Build.VERSION.SDK_INT >= 30) {
            return Environment.isExternalStorageManager();
        }
        return checkSelfPermission(Manifest.permission.READ_EXTERNAL_STORAGE)
               == PackageManager.PERMISSION_GRANTED;
    }

    private void requestAccessThenPick() {
        if (hasFileAccess()) {
            openTreePicker();
            return;
        }
        if (Build.VERSION.SDK_INT >= 30) {
            Intent intent = new Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION,
                                       Uri.parse("package:" + getPackageName()));
            try {
                startActivityForResult(intent, REQUEST_ALL_FILES);
            } catch (RuntimeException e) {
                startActivityForResult(new Intent(Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION),
                                       REQUEST_ALL_FILES);
            }
        } else {
            requestPermissions(new String[] { Manifest.permission.READ_EXTERNAL_STORAGE },
                               REQUEST_READ);
        }
    }

    private void openTreePicker() {
        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
        try {
            startActivityForResult(intent, REQUEST_TREE);
        } catch (RuntimeException e) {
            finishPick("");
        }
    }

    private static void finishPick(String path) {
        pickedPath = path;
        pickState = 2;
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        if (requestCode == REQUEST_ALL_FILES) {
            if (hasFileAccess()) {
                openTreePicker();
            } else {
                finishPick("");
            }
            return;
        }
        if (requestCode == REQUEST_TREE) {
            String path = "";
            if (resultCode == RESULT_OK && data != null && data.getData() != null) {
                path = treeToPath(data.getData());
            }
            finishPick(path);
            return;
        }
        super.onActivityResult(requestCode, resultCode, data);
    }

    @Override
    public void onRequestPermissionsResult(int requestCode, String[] permissions, int[] results) {
        if (requestCode == REQUEST_READ) {
            if (hasFileAccess()) {
                openTreePicker();
            } else {
                finishPick("");
            }
            return;
        }
        super.onRequestPermissionsResult(requestCode, permissions, results);
    }

    /** Identifiant de document « primary:Music » ou « 1234-ABCD:Musique » vers un chemin de fichier */
    static String treeToPath(Uri tree) {
        String id;
        try {
            id = DocumentsContract.getTreeDocumentId(tree);
        } catch (RuntimeException e) {
            return "";
        }
        int colon = id.indexOf(':');
        String volume = colon < 0 ? id : id.substring(0, colon);
        String rest = colon < 0 ? "" : id.substring(colon + 1);
        String root;
        if (volume.equalsIgnoreCase("primary")) {
            root = Environment.getExternalStorageDirectory().getAbsolutePath();
        } else if (volume.equalsIgnoreCase("home")) {
            root = Environment.getExternalStorageDirectory().getAbsolutePath() + "/Documents";
        } else {
            root = "/storage/" + volume;
        }
        return rest.isEmpty() ? root : root + "/" + rest;
    }
}
