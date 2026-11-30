"""Build the arm64 LSPosed APK using an Android SDK, JDK 17 and NDK or Zig."""
import argparse
import hashlib
import os
from pathlib import Path
import secrets
import shutil
import subprocess
from xml.etree import ElementTree
from zipfile import ZIP_DEFLATED, ZIP_STORED, ZipFile

ROOT = Path(__file__).resolve().parents[1]
MAIN = ROOT / "src" / "main"
EXE = ".exe" if os.name == "nt" else ""


def run(*args):
    subprocess.run([str(arg) for arg in args], check=True)


def build():
    p = argparse.ArgumentParser(description=__doc__)
    for name in ("jdk", "sdk", "xposed-api"):
        p.add_argument("--" + name, required=True, type=Path)
    compiler = p.add_mutually_exclusive_group(required=True)
    compiler.add_argument("--ndk", type=Path)
    compiler.add_argument("--zig", type=Path)
    p.add_argument("--android-libs", type=Path, help="Zig only: folder with arm64 Android libc.so and libdl.so")
    p.add_argument("--out", type=Path, default=ROOT / "build")
    p.add_argument("--build-tools", default="36.0.0")
    p.add_argument("--platform", default="android-36")
    args = p.parse_args()
    if hashlib.sha256(args.xposed_api.read_bytes()).hexdigest() != "f48c635f1c7469fdec0e00ad2ea0b7a6b2f5b55065784a35b7ca3a84615e8e25":
        p.error("Expected the original Xposed API 82 JAR")
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    tools = args.sdk / "build-tools" / args.build_tools
    platform = args.sdk / "platforms" / args.platform / "android.jar"
    javabin = args.jdk / "bin"
    classes = out / "classes"
    dex = out / "dex"
    # Only these two known compiler output directories are disposable.
    for folder in (classes, dex):
        if folder.exists():
            shutil.rmtree(folder)
        folder.mkdir()
    native = out / "libdagukeymap.so"
    sources = [MAIN / "c" / name for name in ("bridge.c", "layer.c", "repeat.c", "mouse.c")]
    flags = ["-std=c11", "-Os", "-mno-outline-atomics", "-fPIC", "-ffreestanding",
             "-fno-stack-protector", "-fno-sanitize=all", "-fvisibility=hidden", "-nostdlib", "-shared",
             "-Wl,-z,defs", "-Wl,-z,relro,-z,now", "-Wl,-z,max-page-size=16384",
             "-Wl,-soname,libdagukeymap.so", "-Wl,--build-id=sha1", "-s"]
    if args.ndk:
        clang = next((args.ndk / "toolchains/llvm/prebuilt").glob("*/bin/clang" + EXE))
        run(clang, "--target=aarch64-linux-android34", *flags, *sources, "-ldl", "-lc", "-o", native)
    else:
        if not args.android_libs:
            p.error("--zig requires --android-libs")
        run(args.zig, "cc", "-target", "aarch64-linux-android", *flags, *sources,
            args.android_libs / "libc.so", args.android_libs / "libdl.so", "-o", native)

    aapt = tools / ("aapt2" + EXE)
    res = out / "resources.zip"
    raw = out / "unsigned.apk"
    aligned = out / "aligned.apk"
    version = ElementTree.parse(MAIN / "AndroidManifest.xml").getroot().get("{http://schemas.android.com/apk/res/android}versionName")
    apk = out / ("DaguKeymap-" + version + ".apk")
    run(aapt, "compile", "--dir", MAIN / "res", "-o", res)
    run(aapt, "link", "-o", raw, "-I", platform, "--manifest", MAIN / "AndroidManifest.xml",
        "-A", MAIN / "assets", res)
    run(javabin / ("javac" + EXE), "-encoding", "UTF-8", "-source", "8", "-target", "8", "-bootclasspath", platform,
        "-cp", args.xposed_api, "-d", classes, *sorted((MAIN / "java").rglob("*.java")))
    classjar = out / "module-classes.jar"
    with ZipFile(classjar, "w", ZIP_DEFLATED) as jar:
        for file in sorted(classes.rglob("*.class")):
            jar.write(file, file.relative_to(classes).as_posix())
    java = javabin / ("java" + EXE)
    run(java, "-cp", tools / "lib/d8.jar", "com.android.tools.r8.D8", "--release", "--min-api", "34",
        "--lib", platform, "--classpath", args.xposed_api, "--output", dex, classjar)
    with ZipFile(raw, "a") as archive:
        archive.write(dex / "classes.dex", "classes.dex", ZIP_STORED)
        archive.write(native, "lib/arm64-v8a/libdagukeymap.so", ZIP_STORED)
    run(tools / ("zipalign" + EXE), "-P", "16", "-f", "4", raw, aligned)

    # A local signing identity is created on first build, solely inside the build directory.
    keystore, passfile = out / "module.p12", out / "signing-password.txt"
    if not keystore.exists():
        password = secrets.token_urlsafe(30)
        passfile.write_text(password, encoding="ascii")
        os.environ["DAGU_SIGNING_PASSWORD"] = password
        run(javabin / ("keytool" + EXE), "-genkeypair", "-storetype", "PKCS12", "-keystore", keystore,
            "-storepass:env", "DAGU_SIGNING_PASSWORD", "-keypass:env", "DAGU_SIGNING_PASSWORD",
            "-alias", "dagu", "-keyalg", "RSA", "-keysize", "3072", "-validity", "10000",
            "-dname", "CN=Dagu Keyboard Module")
    os.environ["DAGU_SIGNING_PASSWORD"] = passfile.read_text(encoding="ascii").strip()
    signer = tools / "lib/apksigner.jar"
    run(java, "-jar", signer, "sign", "--ks", keystore, "--ks-key-alias", "dagu", "--ks-pass",
        "env:DAGU_SIGNING_PASSWORD", "--v4-signing-enabled", "false", "--out", apk, aligned)
    run(java, "-jar", signer, "verify", "--verbose", apk)
    run(tools / ("zipalign" + EXE), "-c", "-P", "16", "4", apk)
    bundle = out / ("DaguKeymap-" + version + "-Magisk.zip")
    with ZipFile(bundle, "w", ZIP_DEFLATED) as archive:
        archive.write(apk, "system/app/DaguKeymap/DaguKeymap.apk")
        for name in ("module.prop", "customize.sh"):
            archive.write(ROOT / "magisk" / name, name)
    print(apk)
    print(bundle)


if __name__ == "__main__":
    build()
