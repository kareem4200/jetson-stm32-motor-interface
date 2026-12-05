# STM32 Firmware CI with Jenkins and Docker

This document records how I set up CI for the STM32 motor-interface firmware, the problems I encountered, and the concepts I needed to understand. It is a reference for maintaining the setup or rebuilding it on another Linux machine.

## What the pipeline does

For each Jenkins run, the pipeline:

1. Checks out the repository and initializes the Unity Git submodule.
2. Builds the firmware in **Debug** and **Release** configurations with ARM GCC.
3. Builds and runs the native C unit tests with host GCC, Unity, and CTest.
4. Archives the firmware artifacts so they remain available after the build agent disappears.

**Verified:** Both firmware configurations compiled, all four test suites (`gpio`, `clock`, `pwm`, `motor`) passed, and archived artifacts became visible in Jenkins. These results validate the build and current unit tests—not motor behavior or electrical safety on real hardware.

**Not yet verified:** An SCM polling trigger automatically started a build after a push.

### Setup details

| Item | Value |
| --- | --- |
| Repository | `https://github.com/kareem4200/jetson-stm32-motor-interface/` |
| Jenkins job | `kikis-stm32-firmware` |
| Controller container | `jenkins-controller` |
| Controller image | `jenkins:1.0` (observed during setup; confirm current image) |
| Docker agent image | `stm32-agent:1.0` |
| Agent label | `stm32-agent` |
| Docker Cloud | `stm32-firmware-docker` |
| Socat container | `<SOCAT_CONTAINER>` |
| Shared Docker network | `<DOCKER_NETWORK>` |
| Jenkins home | `/var/jenkins_home` (persistent Docker volume) |
| Jenkins UI | `http://localhost:8080` |

## How the pieces fit together

```text
GitHub ──checkout──> Jenkins pipeline
                         │
                  Jenkins controller
                         │ Docker API requests
                         ▼
                  Socat proxy (TCP)
                         │ forwards to /var/run/docker.sock
                         ▼
                   Host Docker daemon
                         │ starts
                         ▼
                Temporary STM32 agent
                ├── ARM GCC → Debug/Release firmware
                └── Host GCC + Unity + CTest → unit tests
                         │
                         └── archived artifacts → Jenkins home
```

The **controller** schedules jobs, keeps their history, and serves the web UI. The **agent** actually executes builds. The **Docker daemon** creates and removes containers. **Socat** only forwards requests to the Docker daemon; it does not build anything.

The agent is temporary, so changes made manually inside it are lost when it is removed. Build dependencies belong in the **agent Dockerfile**. Jenkins state and archived files belong in a **persistent volume** attached to the controller.

### Docker concepts I needed to distinguish

- **Image vs container:** An image is a reusable template (`stm32-agent:1.0`); a container is one running or stopped instance of that image. `docker exec` takes a **container name or ID**, not an image name.
- **Docker CLI vs daemon:** `docker ps` is a client request; the Docker daemon performs the operation. Jenkins also talks to a Docker daemon to provision agents.
- **Volume vs bind mount:** A named volume preserves Jenkins data across controller replacement. A bind mount exposes a specific host path in a container, such as `/var/run/docker.sock`.
- **Port publishing vs container networking:** `-p 8080:8080` makes the controller's web UI reachable from the host. A shared Docker network lets Jenkins reach Socat by network name; publishing Socat's port to the host is not needed for that connection.
- **Unix socket vs TCP socket:** `/var/run/docker.sock` is a local filesystem-based communication endpoint. Socat bridges TCP requests from Jenkins to that Unix socket.

**Security:** Access to the unrestricted Docker API is effectively host-level privilege. The Socat endpoint must not be exposed to untrusted containers, the LAN, or the internet. This local arrangement deserves hardening before use with untrusted code or contributors.

## Jenkins configuration

The job uses **Pipeline script from SCM**: Jenkins reads `Jenkinsfile` from `main` and checks out the source into the agent workspace. In **Pipeline script** mode (Groovy entered directly in Jenkins), the repository is not automatically checked out; an explicit checkout is needed.

In **Manage Jenkins → Clouds**, the Docker agent template needs:

| Setting | Value |
| --- | --- |
| Docker Host URI | `tcp://<SOCAT_CONTAINER>:2375` on a suitable shared network; previously an IP-based URI worked |
| Docker image | `stm32-agent:1.0` |
| Label | `stm32-agent` |
| Connection method | **Attach Docker container** (Java required; no SSH server) |
| Remote filesystem root | `/home/jenkins/agent` |
| Image pull strategy | **Never pull**, because the agent image was built on the same host daemon |

The name `stm32-agent` in the Jenkinsfile is an **agent label**, whereas `stm32-agent:1.0` is a **Docker image and tag**. Jenkins matches the label to a template and asks Docker to start a container from that image.

The Unity dependency is a Git submodule at `3rd_party/Unity`. Its URL must be accessible to CI; switching it from SSH to HTTPS solved a checkout problem. The pipeline initializes it with:

```bash
git submodule sync --recursive
git submodule update --init --recursive
```

## Build and test commands

**CMake configures**, **Ninja builds**, **GCC compiles and links**, and **CTest executes tests**. Configuration and compilation are separate steps. `-D` sets CMake cache variables during configuration, not during `cmake --build`.

Run firmware builds from `firmware/`:

```bash
cmake --preset Debug
cmake --build build/Debug
cmake --preset Release
cmake --build build/Release
```

Run native tests from `firmware/test/`:

```bash
cmake --preset Test
cmake --build ../build/Test
ctest --test-dir ../build/Test --output-on-failure --no-tests=error
```

Two compilers are necessary: `arm-none-eabi-gcc` produces code for the STM32, while native `gcc` produces Linux executables that CI can run. The two configurations use different build directories and toolchains. A passing host-side test does not prove that STM32 registers or real pins behave correctly.

The `dir('firmware') { ... }` step in Jenkins changes the working directory for its nested steps. This matters because separate `sh` steps use separate shells: a `cd firmware` inside one `sh` does **not** carry over to the next.

### Preserving ELF and BIN files

The compiled files initially live in the temporary agent's workspace, not in the controller's `/var/jenkins_home/workspace`. The Jenkinsfile's `archiveArtifacts` step copies selected outputs to persistent Jenkins storage after a successful run. We configured archiving for Debug and Release `.elf`/`.bin` files.

In the UI: **job → build number → Build Artifacts**.

With the default local Jenkins artifact manager, the on-disk location is:

```text
/var/jenkins_home/jobs/kikis-stm32-firmware/builds/<BUILD_NUMBER>/archive/
```

Remember that archiving does **not** create a `.bin` file; the firmware build must generate it, for example via `arm-none-eabi-objcopy`. Also, `allowEmptyArchive: false` only fails when *none* of the patterns match. To require every expected output, check each file with `test -f` before archiving.

## Docker commands I am likely to need again

Run these on the **Linux host** unless otherwise noted. Replace placeholders with names from the current machine.

```bash
# Find images, containers, networks and volumes
docker ps -a
docker image ls
docker network ls
docker volume ls

# Inspect the running setup before changing anything
docker inspect jenkins-controller --format '{{json .Mounts}}'
docker inspect jenkins-controller --format '{{json .NetworkSettings.Networks}}'
docker logs --tail 100 jenkins-controller

# Enter the controller container
docker exec -it jenkins-controller bash

# Inspect and test the locally built agent image
docker run --rm stm32-agent:1.0 arm-none-eabi-gcc --version
docker run --rm stm32-agent:1.0 cmake --version

# Build an updated agent image after editing its Dockerfile
docker build -t stm32-agent:1.0 -f <AGENT_DOCKERFILE> <BUILD_CONTEXT>

# Read artifacts on the controller
docker exec jenkins-controller ls -R \
  /var/jenkins_home/jobs/kikis-stm32-firmware/builds/<BUILD_NUMBER>/archive/

# Copy one archived file to the host
docker cp \
  jenkins-controller:/var/jenkins_home/jobs/kikis-stm32-firmware/builds/<BUILD_NUMBER>/archive/firmware/build/Release/firmware.elf \
  ./firmware-release.elf
```

Useful Docker run flags: `-d` runs in the background, `--name` assigns a container name, `--network` attaches a network, `-p HOST:CONTAINER` publishes a port, and `-v SOURCE:TARGET` mounts a volume or host path. `--rm` removes a temporary container when it exits. **Do not recreate the Jenkins controller before confirming its volume and data.**


## Problems worth remembering

| Problem | Cause and solution |
| --- | --- |
| Jenkins failed to pull `stm32-agent` | The image was built locally, not published to a registry. Use the exact image tag `stm32-agent:1.0` and set the Docker agent's pull strategy to **Never pull**. |
| Firmware files were missing from Jenkins build history | The binaries were generated inside a temporary Docker agent, not the controller. Add `archiveArtifacts` to the Jenkinsfile to preserve them after the build. |
| `403 No valid crumb was included` when testing the Docker Cloud connection | Jenkins rejected the request because its CSRF protection requires a valid crumb. Check the browser session and Jenkins URL configuration. For API requests, retrieve and submit a valid crumb or authenticate using an API token. |

### Jenkins 403 — Missing CSRF crumb

When clicking **Test Connection** in the Docker Cloud configuration, Jenkins may return:

```text
HTTP ERROR 403
No valid crumb was included in the request
URI: /manage/descriptorByName/io.jenkins.docker.client.DockerAPI/testConnection
```

A crumb is a CSRF protection token used by Jenkins to verify requests that change server state.

To retrieve one:

```bash
curl -u "<username>:<api-token>" \
  http://localhost:8080/crumbIssuer/api/json
```

The response contains the crumb and the HTTP header name used to submit it.

**Note:** Retrieving a crumb alone does not fix a failed browser request. If the error occurs in the Jenkins UI, try logging in again and refreshing the configuration page. If it persists, check that the Jenkins URL and browser session are consistent. Scripted requests using username/API-token authentication generally do not require a crumb.

## Running CI automatically

For a Jenkins controller reachable only at `localhost`, **Poll SCM** is simpler than a GitHub webhook:

```cron
H/5 * * * *
```

This means Jenkins checks for repository changes approximately every five minutes, at a job-specific offset. `H` distributes polling load; `*` means all allowed values in that field. **Poll SCM** builds when changes are detected; **Build periodically** runs even without changes. A webhook instead requires GitHub to reach a secured public Jenkins endpoint, which `localhost` is not.

**Status:** Polling was discussed as the appropriate option, but an automatically triggered run was not confirmed in the available logs.

## If I need to recreate this setup

1. Start Docker and a Jenkins controller with port `8080` published and `/var/jenkins_home` on a persistent volume.
2. Set up a trusted Docker connection for Jenkins (the current installation uses Socat); record `<DOCKER_NETWORK>` and `<SOCAT_CONTAINER>`.
3. Build the `stm32-agent:1.0` image with Java, Git, CMake, Ninja, native GCC, ARM GCC and Newlib.
4. Configure Jenkins Docker Cloud, the `stm32-agent` label, Attach connection, and local-image pull policy.
5. Create a Pipeline-from-SCM job pointing to `main` and the repository's `Jenkinsfile`.
6. Run a pipeline; confirm submodules, Debug/Release builds, all four test suites, and downloadable ELF/BIN artifacts.
7. Verify a real commit triggers CI if SCM polling is enabled.

The Jenkinsfile and Dockerfiles in the repository are the source of truth for the executable configuration. This note explains **why** they are set up that way and how to diagnose them.
