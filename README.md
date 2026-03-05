# Information Retrieval 
Проект реализует учебную поисковую систему:
- сбор корпуса документов с хранением в MongoDB;
- токенизация и стемминг;
- построение булева индекса;
- булев поиск (AND / OR / NOT и скобки);
- интерфейсы: Web и CLI.

---

## Запуск crawler для сбора корпуса документов

```bash
cd crawler

# Запуск mongo
docker compose up -d

# Запуск crawler
python main.py config.yaml
```

## Поиск
Из корня проекта
```bash
cd search_engine

docker compose up -d
```
### CLI
```bash
echo "mongodb AND (комедия OR триллер) NOT драма" | docker compose run --rm -T search /app/search_cli --index /data/index.bin
```

### Web

Откройте:
- http://localhost:8080
