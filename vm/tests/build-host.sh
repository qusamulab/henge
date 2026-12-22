#!/bin/sh
# Builds vm/tests/hosttest.dex: the Activity tests/test_vm_host.c runs through the VM host.
set -e
cd "$(dirname "$0")"
. ../../scripts/java-env.sh
H=build/host
rm -rf $H && mkdir -p $H/classes $H/dex
javac $JAVAC_FLAGS -cp "$ANDROID_JAR" -d $H/classes host/*.java
"$D8" --release --min-api 24 --lib "$ANDROID_JAR" --output $H/dex $(find $H/classes -name '*.class')
cp $H/dex/classes.dex hosttest.dex
echo "hosttest.dex: $(wc -c < hosttest.dex) bytes"
