package org.or2mod.client;

import android.content.ContentResolver;
import android.database.Cursor;
import android.net.Uri;
import android.provider.DocumentsContract;
import android.provider.DocumentsContract.Document;
import java.io.*;
import java.nio.file.*;
import java.util.*;
import java.util.function.Consumer;

final class GameImport {
    static final String EXE = "OR2006C2C.EXE";
    private static final String[] COLUMNS = {
        Document.COLUMN_DOCUMENT_ID, Document.COLUMN_DISPLAY_NAME,
        Document.COLUMN_MIME_TYPE, Document.COLUMN_SIZE
    };

    private final ContentResolver resolver;
    private final Uri tree;
    private final Consumer<String> status;
    private final byte[] buffer = new byte[256 * 1024];
    private long bytes, lastUpdate;
    private int count;

    GameImport(ContentResolver resolver, Uri tree, Consumer<String> status) {
        this.resolver = resolver;
        this.tree = tree;
        this.status = status;
    }

    static boolean ready(File dir) {
        return new File(dir, EXE).length() > 0;
    }

    private static void remove(Path root) throws IOException {
        if (Files.isDirectory(root, LinkOption.NOFOLLOW_LINKS)) {
            try (DirectoryStream<Path> children = Files.newDirectoryStream(root)) {
                for (Path child : children) remove(child);
            }
        }
        Files.deleteIfExists(root);
    }

    static void recover(File root) throws IOException {
        File old = new File(root, ".or2-previous");
        File pc = new File(root, "pc");
        if (!pc.exists() && old.exists()) Files.move(old.toPath(), pc.toPath());
    }

    void install(File root) throws IOException {
        File pc = new File(root, "pc");
        File stage = new File(root, ".or2-import");
        File old = new File(root, ".or2-previous");
        recover(root);
        remove(stage.toPath());
        Files.createDirectory(stage.toPath());
        try {
            copyFolder(DocumentsContract.getTreeDocumentId(tree), stage, 0);
            if (!ready(stage) || count < 2)
                throw new IOException("Choose the complete game folder, including " + EXE + " and its data files.");
            checkCancelled();
            remove(old.toPath());
            if (pc.exists()) Files.move(pc.toPath(), old.toPath());
            try {
                Files.move(stage.toPath(), pc.toPath());
            } catch (IOException error) {
                recover(root);
                throw error;
            }
        } finally {
            remove(stage.toPath());
        }
        remove(old.toPath());
    }

    private static void checkCancelled() throws InterruptedIOException {
        if (Thread.currentThread().isInterrupted()) throw new InterruptedIOException("Import cancelled.");
    }

    private void copyFolder(String id, File dir, int depth) throws IOException {
        checkCancelled();
        if (depth > 48) throw new IOException("Too many nested folders.");
        Uri children = DocumentsContract.buildChildDocumentsUriUsingTree(tree, id);
        try (Cursor rows = resolver.query(children, COLUMNS, null, null, null)) {
            if (rows == null || rows.getExtras().getBoolean(DocumentsContract.EXTRA_LOADING))
                throw new IOException("Folder unavailable. Select a local folder in Downloads.");
            if (depth == 0) {
                boolean found = false;
                while (rows.moveToNext()) {
                    if (EXE.equalsIgnoreCase(rows.getString(1)) && !Document.MIME_TYPE_DIR.equals(rows.getString(2))) {
                        found = true;
                        break;
                    }
                }
                if (!found) throw new IOException("Select the folder that directly contains " + EXE + ".");
                rows.moveToPosition(-1);
            }
            while (rows.moveToNext()) {
                checkCancelled();
                String child = rows.getString(0);
                String name = rows.getString(1);
                if (name == null || name.isEmpty() || name.equals(".") || name.equals("..")
                        || name.contains("/") || name.contains("\\") || name.indexOf(0) >= 0)
                    throw new IOException("Invalid file name in game folder.");
                if (depth == 0 && EXE.equalsIgnoreCase(name)) name = EXE;
                File target = new File(dir, name);
                if (Document.MIME_TYPE_DIR.equals(rows.getString(2))) {
                    Files.createDirectory(target.toPath());
                    copyFolder(child, target, depth + 1);
                } else {
                    copyFile(child, target, rows.isNull(3) ? -1 : rows.getLong(3));
                }
            }
        }
    }

    private void copyFile(String id, File file, long size) throws IOException {
        if (size > file.getParentFile().getUsableSpace())
            throw new IOException("Not enough space. Free room for a copy of the game and retry.");
        Uri source = DocumentsContract.buildDocumentUriUsingTree(tree, id);
        long copied = 0;
        try (InputStream in = resolver.openInputStream(source);
             OutputStream out = Files.newOutputStream(file.toPath(), StandardOpenOption.CREATE_NEW)) {
            if (in == null) throw new IOException("Cannot open " + file.getName());
            int n;
            while ((n = in.read(buffer)) != -1) {
                checkCancelled();
                out.write(buffer, 0, n);
                copied += n;
                bytes += n;
                long now = android.os.SystemClock.elapsedRealtime();
                if (now - lastUpdate > 250) {
                    status.accept("Importing " + file.getName() + "\n" + count + " files  ·  " + (bytes >> 20) + " MiB copied");
                    lastUpdate = now;
                }
            }
        }
        if (size >= 0 && copied != size) throw new IOException("Incomplete copy of " + file.getName());
        count++;
    }
}
