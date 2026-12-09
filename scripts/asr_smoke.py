#!/usr/bin/env python3
"""Exercise the actual JNI library: model loading, Russian output, cancellation, reuse.

Build the host library with the app's CMakeLists.txt (needs CMake, C++ and a JDK),
then pass its directory, one catalog model, and a 16 kHz mono PCM16 Russian WAV.
No device performance or whispered-speech accuracy claim follows from this test.
"""
import argparse
import hashlib
import os
from pathlib import Path
import subprocess
import tempfile
import wave

MODELS = {
    "818710568da3ca15689e31a743197b520007872ff9576237bda97bd1b469c3d7": 32152673,
    "422f1ae452ade6f30a004d7e5c6a43195e4433bc370bf23fac9cc591f01a8898": 59707625,
    "ae85e4a935d7a567bd102fe55afc16bb595bdb618e11b2fc7591bc08120411bb": 190085487,
}

JAVA = r"""
package io.helpermic.companion.asr;
import java.nio.*;
import java.nio.file.*;
import java.util.concurrent.atomic.AtomicBoolean;
import java.util.concurrent.atomic.AtomicInteger;
public final class NativeWhisper {
  static { System.loadLibrary("helpermic_asr"); }
  public native long create(String path);
  public native String transcribe(long handle, float[] samples, int threads, AtomicBoolean cancelled, AtomicInteger stage);
  public native void destroy(long handle);
  static float[] decode(String filename) throws Exception {
    byte[] b = Files.readAllBytes(Path.of(filename));
    ByteBuffer h = ByteBuffer.wrap(b).order(ByteOrder.LITTLE_ENDIAN);
    for (int p=12;p+8<=b.length;) {
      int n=h.getInt(p+4);
      if(new String(b,p,4,java.nio.charset.StandardCharsets.US_ASCII).equals("data")) {
        float[] s=new float[n/2];
        for(int i=0;i<s.length;i++)s[i]=h.getShort(p+8+2*i)/32768f;
        return s;
      }
      p += 8+n+(n&1);
    }
    throw new IllegalArgumentException("no PCM data");
  }
  public static void main(String[] args) throws Exception {
    NativeWhisper n=new NativeWhisper();
    long h=n.create(args[0]);
    if(h==0) throw new AssertionError("model initialization failed");
    try {
      try { n.transcribe(h,new float[10],4,new AtomicBoolean(), new AtomicInteger()); throw new AssertionError("bad duration accepted"); }
      catch(IllegalStateException expected) { System.out.println("PASS invalid duration"); }
      float[] s=decode(args[1]);
      AtomicBoolean flag=new AtomicBoolean(true);
      if(!n.transcribe(h,s,4,flag,new AtomicInteger()).isEmpty())throw new AssertionError("cancel flag ignored");
      System.out.println("PASS pre-cancellation");
      flag.set(false);
      Thread canceller=new Thread(()->{try { Thread.sleep(100); } catch(InterruptedException ignored){} flag.set(true);});
      canceller.start();
      String cancelled=n.transcribe(h,s,4,flag,new AtomicInteger());
      canceller.join();
      if(!cancelled.isEmpty())throw new AssertionError("mid-inference cancellation ignored");
      System.out.println("PASS mid-inference cancellation");
      String result=n.transcribe(h,s,4,new AtomicBoolean(),new AtomicInteger());
      if(result.isBlank())throw new AssertionError("empty transcript after cancelled requests");
      if(!result.matches("(?s).*[А-Яа-яЁё].*")) throw new AssertionError("no Cyrillic transcript");
      System.out.println("PASS Russian Unicode transcript: "+result.trim());
    } finally { n.destroy(h); }
    System.out.println("PASS native context released");
  }
}
"""

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--native-dir", required=True, type=Path)
    p.add_argument("--model", required=True, type=Path)
    p.add_argument("--wav", required=True, type=Path)
    p.add_argument("--java-home", type=Path, default=os.environ.get("JAVA_HOME"))
    args = p.parse_args()
    model = args.model.resolve(strict=True)
    wav = args.wav.resolve(strict=True)
    with model.open("rb") as model_file:
        digest = hashlib.file_digest(model_file, "sha256").hexdigest()
    assert MODELS.get(digest) == model.stat().st_size, "model size / SHA-256 differs from catalog"
    with wave.open(str(wav)) as f:
        assert (f.getframerate(), f.getnchannels(), f.getsampwidth()) == (16000, 1, 2)
        assert 4000 <= f.getnframes() <= 480000
    native = args.native_dir.resolve(strict=True)
    jdk = args.java_home
    java = str(jdk / "bin/java") if jdk else "java"
    javac = str(jdk / "bin/javac") if jdk else "javac"
    with tempfile.TemporaryDirectory(prefix="helpermic-jni-smoke-") as temporary:
        root = Path(temporary)
        source = root / "io/helpermic/companion/asr/NativeWhisper.java"
        source.parent.mkdir(parents=True)
        source.write_text(JAVA, encoding="utf-8")
        subprocess.run([javac, "-encoding", "UTF-8", "-d", str(root), str(source)], check=True)
        subprocess.run([java, "-Djava.library.path=" + str(native), "-cp", str(root),
                        "io.helpermic.companion.asr.NativeWhisper", str(model), str(wav)],
                       check=True, timeout=180)

if __name__ == "__main__":
    main()
