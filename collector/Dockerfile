# Stage 1: compile the collector and run the unit tests
FROM alpine:3.25.1 AS build
RUN apk add --no-cache g++ cmake make
WORKDIR /src
COPY . .
# Warnings are errors, and a failing test stops the image build.
# Static linking means the final image needs no C++ runtime library.
RUN cmake -S . -B build \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_COMPILE_WARNING_AS_ERROR=ON \
        -DCMAKE_EXE_LINKER_FLAGS=-static \
    && cmake --build build --parallel \
    && ctest --test-dir build --verbose

# Stage 2: only the finished program, without the compiler
FROM alpine:3.25.1
RUN adduser -D -H -s /sbin/nologin collector
COPY --from=build /src/build/collector /usr/local/bin/collector
USER collector
EXPOSE 9200
ENTRYPOINT ["/usr/local/bin/collector"]
