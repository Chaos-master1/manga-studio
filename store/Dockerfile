FROM python:3.12-slim

WORKDIR /app
COPY requirements.txt .
RUN pip install --no-cache-dir -r requirements.txt

COPY seed_packs.py server.py ./
COPY web ./web

ENV CROW_STORE_HOST=0.0.0.0
ENV CROW_STORE_PORT=8787
ENV CROW_STORE_DATA_DIR=/data

VOLUME ["/data"]
EXPOSE 8787
CMD ["python", "server.py"]
