# controltogether-relay from the sources, as a small container image (docs/relay.md). From the
# top of the repository:
#
#   docker build -t controltogether-relay -f scripts/relay/Dockerfile .
#   docker run -d --name controltogether-relay --restart unless-stopped --network host \
#       -v controltogether-relay:/data controltogether-relay
#   docker logs controltogether-relay        # the link to paste into the app
#
# The released image (ghcr.io/crypto90/controltogether-relay) is the same, made from the files of
# a release (Dockerfile.release).

FROM docker.io/library/alpine:3.22 AS build
RUN apk add --no-cache build-base cmake ninja git linux-headers openssl-dev openssl-libs-static
WORKDIR /src
# The library and the relay, and the project's file that says its version
COPY CMakeLists.txt CMakeLists.txt
COPY coplay coplay
RUN cmake -S coplay -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCOPLAY_ENABLE_TESTS=OFF \
		-DCOPLAY_ENABLE_SIM=OFF -DCOPLAY_ENABLE_RELAY=ON -DCOPLAY_RELAY_STATIC=ON -DOPENSSL_USE_STATIC_LIBS=TRUE \
	&& cmake --build build --target controltogether-relay \
	&& strip build/controltogether-relay \
	&& mkdir -p /data && chown 65534:65534 /data

FROM scratch
COPY --from=build /src/build/controltogether-relay /controltogether-relay
COPY --from=build --chown=65534:65534 /data /data
ENV PSRPT_RELAY_DATA=/data
USER 65534:65534
VOLUME /data
# The host and guests in the app; guests in a web browser
EXPOSE 9410/udp 9411/udp
ENTRYPOINT ["/controltogether-relay"]
