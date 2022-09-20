# TR181 compatible MQTT client

## Introduction

This is an Ambiorix plug-in for a TR-181 compatible MQTT client.

## Building

### Prerequisites

- [libamxc](https://gitlab.com/prpl-foundation/components/ambiorix/libraries/libamxc)
- [libamxp](https://gitlab.com/prpl-foundation/components/ambiorix/libraries/libamxp)
- [libamxj](https://gitlab.com/prpl-foundation/components/ambiorix/libraries/libamxj)
- [libamxd](https://gitlab.com/prpl-foundation/components/ambiorix/libraries/libamxd)
- [libamxb](https://gitlab.com/prpl-foundation/components/ambiorix/libraries/libamxb)
- [libamxo](https://gitlab.com/prpl-foundation/components/ambiorix/libraries/libamxo)
- [libimtp](https://gitlab.com/soft.at.home/usp/libraries/libimtp)
- [libsahtrace](https://gitlab.com/soft.at.home/network/libsahtrace)
- [libmosquitto](https://gitlab.com/soft.at.home/network/libmosquitto)
- [libnetmodel](https://gitlab.com/prpl-foundation/components/core/libraries/libnetmodel)

You can install these libraries from source or using their debian packages. To install them from source, refer to their corresponding repositories for more information.
To install them using debian packages, you can run

```bash
sudo apt update
sudo apt install sah-lib-sahtrace-dev libamxc libamxp libamxj libamxd libamxb libamxo libimtp sah-lib-mosquitto-dev libnetmodel
```

Note that a patched version of `mosquitto` is needed, because this contains 2 extra API functions for asynchronously connecting to the MQTT broker, which are not available in the open source version [yet](https://github.com/eclipse/mosquitto/pull/2345).

### Build and install tr181-mqtt

1. Clone the git repository

    To be able to build it, you need the source code. So open the desired target directory and clone this plug-in in it.

    ```bash
    mkdir ~/workspace/amx/plugins
    cd ~/workspace/amx/plugins
    git clone git@gitlab.com:soft.at.home/plugins/tr181-mqtt.git
    ``` 

1. Build it

    When using the internal gitlab, you must define an environment variable `VERSION_PREFIX` before building.

    ```bash
    export VERSION_PREFIX="master_"
    ```

    After the variable is set, you can build the plug-in.

    ```bash
    cd ~/workspace/amx/plugins/tr181-mqtt
    make
    ```

1. Install it

    You can use the install target in the makefile to install the plug-in

    ```bash
    cd ~/workspace/amx/plugins/tr181-mqtt
    sudo -E make install
    ```

### Running the plug-in

During installation a symbolic link is created to amxrt:

```text
/usr/bin/tr181-mqtt -> /usr/bin/amxrt
```

This allows you to run the MQTT client using the `tr181-mqtt` command. `amxrt` will find the relevant odl files in `/etc/amx/tr181-mqtt`. In the current configuration (see `odl/tr181-mqtt.odl`) all files from the directory `/etc/amx/tr181-mqtt/defaults` are loaded on startup of the MQTT plug-in. You can add your own odl files here if you want to add your own `MQTT.Client.` instances.
