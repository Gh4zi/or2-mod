package org.or2mod.client;

import com.google.protobuf.CodedInputStream;
import java.io.IOException;
import java.io.InputStream;
import java.util.HashMap;
import java.util.Map;

// Read only signal and symbolic frames from AOSP debuggerd/proto/tombstone.proto.
// Do not copy raw memory, registers, command lines or absolute paths.
final class NativeTrace {
    private static CodedInputStream child(CodedInputStream in) throws IOException {
        return CodedInputStream.newInstance(in.readByteArray());
    }

    static String read(InputStream input) throws IOException {
        CodedInputStream in = CodedInputStream.newInstance(input);
        in.setSizeLimit(16 * 1024 * 1024);
        int tid = 0;
        String signal = "";
        Map<Integer, String> threads = new HashMap<>();
        for (int tag; (tag = in.readTag()) != 0;) {
            switch (tag) {
                case 48: tid = in.readUInt32(); break;
                case 82: signal = signal(child(in)); break;
                case 130: threadEntry(child(in), threads); break;
                default: in.skipField(tag);
            }
        }
        return signal + "\n" + threads.getOrDefault(tid, "No crashing thread saved.\n");
    }

    private static String signal(CodedInputStream in) throws IOException {
        String name = "", code = "";
        for (int tag; (tag = in.readTag()) != 0;) {
            if (tag == 18) name = in.readString();
            else if (tag == 34) code = in.readString();
            else in.skipField(tag);
        }
        return name + " " + code;
    }

    private static void threadEntry(CodedInputStream in, Map<Integer, String> threads) throws IOException {
        int id = 0, count = 0;
        String name = "";
        StringBuilder frames = new StringBuilder();
        for (int tag; (tag = in.readTag()) != 0;) {
            if (tag == 8) id = in.readUInt32();
            else if (tag == 18) {
                CodedInputStream thread = child(in);
                for (int field; (field = thread.readTag()) != 0;) {
                    if (field == 18) name = thread.readString();
                    else if (field == 34 && count < 16)
                        frames.append('#').append(count++).append(' ').append(frame(child(thread))).append('\n');
                    else thread.skipField(field);
                }
            } else in.skipField(tag);
        }
        threads.put(id, name + "\n" + frames);
    }

    private static String frame(CodedInputStream in) throws IOException {
        long pc = 0, offset = 0;
        String function = "", file = "", build = "";
        for (int tag; (tag = in.readTag()) != 0;) {
            switch (tag) {
                case 8: pc = in.readUInt64(); break;
                case 34: function = in.readString(); break;
                case 40: offset = in.readUInt64(); break;
                case 50: file = in.readString(); break;
                case 66: build = in.readString(); break;
                default: in.skipField(tag);
            }
        }
        String module = file.substring(file.lastIndexOf('/') + 1);
        if (module.isEmpty()) module = "unknown";
        return module + " +0x" + Long.toHexString(pc)
            + (build.isEmpty() ? "" : " [" + build.substring(0, Math.min(8, build.length())) + "]")
            + (function.isEmpty() ? "" : " " + function.substring(0, Math.min(96, function.length())) + "+" + offset);
    }
}
