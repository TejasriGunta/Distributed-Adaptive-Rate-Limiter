# Unchanged in spirit from the original project's ml/ service -- still
# plain FastAPI + onnxruntime, just relocated to ml-service/ alongside the
# new C++ core. Train a model before building the image (see README):
#   python generate_data.py && python train_model.py

FROM python:3.11-slim

WORKDIR /app

COPY requirements.txt .
RUN pip install --no-cache-dir -r requirements.txt

COPY . .

EXPOSE 8000
CMD ["uvicorn", "serve:app", "--host", "0.0.0.0", "--port", "8000"]
