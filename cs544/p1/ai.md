# AI Usage in Part 2

### Q1. What prompt did you use to generate the initial Dockerfile? (1 point)

#### A:
```
Write a Dockerfile named "Dockerfile.ollama" that can be built with the command "docker build -f Dockerfile.ollama -t p1-ollama ."

It should start from the latest LTS version of Ubuntu. Inside the image, you should have ollama installed, with the "gemma3:1b" model already pulled.

also explain how to install, run, and prompt ollama
```
---
### Q2. What contents for the Dockerfile did in initially suggest? (2 points)

#### A:
```Docker
# Start from latest Ubuntu LTS
FROM ubuntu:24.04

ARG DEBIAN_FRONTEND=noninteractive

# Base packages
RUN apt-get update && apt-get install -y \
    curl ca-certificates gnupg procps bash \
    && rm -rf /var/lib/apt/lists/*

# Install Ollama
RUN curl -fsSL https://ollama.com/install.sh | sh

# Use a dedicated models directory so it can be mounted as a volume
ENV OLLAMA_MODELS=/models
RUN mkdir -p /models

# Pre-pull the requested model during build
# Start the server briefly to enable pulling, then stop it
RUN bash -lc 'OLLAMA_HOST=127.0.0.1:11434 ollama serve & \
    sleep 5 && \
    ollama pull gemma3:1b || true && \
    pkill ollama || true'

# Listen on all interfaces inside the container
ENV OLLAMA_HOST=0.0.0.0:11434

EXPOSE 11434

# Default command runs the Ollama server
ENTRYPOINT ["ollama"]
CMD ["serve"]
```
---
### Q3. Was there anything in the recommended file that was unusual, new to you, or not taught in class? (3 points)

#### A:
1. The use of `-fsSL` with curl was new to me. I learned that these flags combine multiple options to make the command safer and more reliable.
2. The pattern `|| true` was new to me. I realized it is used to prevent the build from failing even if the preceding command errors out.
3. The `EXPOSE 11434` instruction was new to me. I found that it is a way to declare which port the container is expected to use.
4. The use of `ENTRYPOINT ["ollama"]` was also new to me. I learned that ENTRYPOINT defines the main executable, while CMD provides default arguments to it.
---
### Q4. For the example you gave above, how did you verify what Gemini suggested is correct? (4 points)

For example, if you tried running some code to verify, describe that.  Or if you asked it for a citation, please link to what Gemini cited, and comment on whether the documentation supports Gemini's claims.

#### A:
To verify Gemini's suggestion, I first checked **Ollama's official documentation** and confirmed that `/api/tags` is a valid endpoint for checking server. I then reviewed the Dockerfile line by line, ensuring all commands like `apt-get` for installing dependencies, `curl -fsSL https://ollama.com/install.sh` for installing Ollama, `ollama pull gemma3:1b` for pre-pulling the model, and the pairing of `ENTRYPOINT ["ollama"]` with `CMD ["serve"]` all made sense. Finally, I tried running the code by building the image with `docker build -f Dockerfile.ollama -t p1-ollama .`, launching the container, and calling curl `http://localhost:11434/api/tags`. The fact that this returned a valid response confirmed that Gemini's output was correct.

---

### Q5. What is something that you had to fix or simplify about Gemini's original output? (4 points)

If you manually fixed something, say what.  If you fixed via followup prompts, please share at least one such prompt.

#### A:
One thing I fixed about Gemini's original output was the way it tried to pre-pull the gemma3:1b model.<br>
Gemini's first version used:
```Docker
RUN bash -lc 'OLLAMA_HOST=127.0.0.1:11434 ollama serve & \
sleep 5 && \
ollama pull gemma3:1b || true && \
pkill ollama || true'
```
This relied on a **fixed sleep 5**, which is unreliable because the server may take longer than 5 seconds to start. I fixed it by changing to a loop that checks readiness via the API:
```Docker
RUN (ollama serve &) \
  && until curl -s http://localhost:11434/api/tags >/dev/null 2>&1; do \
        echo "Waiting for Ollama to be ready..."; \
        sleep 2; \
      done \
  && ollama pull gemma3:1b \
  && pkill ollama
```
That way, the Docker build waits until the Ollama server is actually listening before attempting to pull the model.

**Prompt**: 
> Can you improve the sleep 5 approach in the Dockerfile so that it waits until the Ollama server is actually ready before pulling the model?

---

### Q6. After building the image, how did you verify the resulting Docker image works as intended? (6 points)

Details here...

#### A:
I verified Gemini's suggestion by actually running the commands it proposed. 
- First, I built the Docker image using <br>
`docker build -f Dockerfile.ollama -t p1-ollama .`<br>
- Then, I launched the container with<br>
`docker run -d --name p1-ollama -p 11434:11434 -v ollama_models:/models p1-ollama`<br>
- and confirmed that it was running correctly using `docker ps` which returned:<br>
`eadb5cf9067d   p1-ollama   "ollama serve"   31 minutes ago   Up 31 minutes   0.0.0.0:11434->11434/tcp, [::]<br>:11434->11434/tcp   p1-ollama`<br>
- To check whether the Ollama API was accessible, I used<br>
`curl http://localhost:11434/api/tags`<br>
- I also directly ran the model inside the container with
`docker exec -it p1-ollama ollama run gemma3:1b`
and verified that it produced text output when prompted interactively.
- Finally, I tested the model by calling the generate endpoint with a JSON payload:<br>
  ```
  curl http://localhost:11434/api/generate \
    -H "Content-Type: application/json" \
    -d '{"model":"gemma3:1b","prompt":"Write a haiku about databases."}'
  ```