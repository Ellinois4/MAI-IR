import os
import yaml
import re
from pymongo import MongoClient
from bs4 import BeautifulSoup


OUTPUT_DIR = "corpus_files"


def load_config(config_path: str):
    with open(config_path, 'r', encoding='utf-8') as f:
        return yaml.safe_load(f)


def clean_text(text):
    if not text:
        return ""
    text = text.replace('\xa0', ' ').replace('\r', ' ')
    text = re.sub(r'\s+', ' ', text)
    return text.strip()


def extract_article_data(html_content):
    if not html_content:
        return None

    soup = BeautifulSoup(html_content, "lxml")

    title = "Без заголовка"
    h1 = soup.find("h1", id="firstHeading") or soup.find("h1")
    if h1:
        title = clean_text(h1.get_text(" ", strip=True))

    for tag in soup(["script", "style", "noscript", "iframe", "svg", "button", "form"]):
        tag.decompose()

    content_root = soup.select_one("#mw-content-text")
    if content_root is None:
        content_root = soup.body if soup.body else soup

    selectors_to_remove = [
        "#toc",                          
        ".toc",
        ".navbox", ".vertical-navbox",     
        ".infobox",                       
        ".metadata", ".ambox", ".tmbox",   
        ".hatnote", ".dablink",           
        ".mw-editsection",                
        ".mw-references-wrap",            
        ".reflist",                       
        ".refbegin", ".refend",
        ".references",                    
        ".noprint",                       
        ".mw-empty-elt",
        ".catlinks",                      
        ".mw-indicators",
        ".mw-parser-output > table",      
    ]

    for sel in selectors_to_remove:
        for node in content_root.select(sel):
            node.decompose()

    for node in content_root.select(".thumb, .gallery, figure, .mw-file-element"):
        node.decompose()

    for sup in content_root.find_all("sup"):
        sup.decompose()

    description = "Описание отсутствует"
    meta_desc = soup.find("meta", attrs={"name": "description"})
    if meta_desc and meta_desc.get("content"):
        description = clean_text(meta_desc["content"])
    else:
        first_p = content_root.find("p")
        while first_p and len(clean_text(first_p.get_text(" ", strip=True))) < 40:
            first_p = first_p.find_next("p")
        if first_p:
            description = clean_text(first_p.get_text(" ", strip=True))

    full_text = clean_text(content_root.get_text(separator=" ", strip=True))

    if not full_text or len(full_text) < 200:
        return {"title": title, "description": description, "text": ""}

    return {
        "title": title,
        "description": description,
        "text": full_text
    }


def main():
    if not os.path.exists("config.yaml"):
        print("Ошибка: файл config.yaml не найден.")
        return

    config = load_config("config.yaml")

    if not os.path.exists(OUTPUT_DIR):
        os.makedirs(OUTPUT_DIR)

    try:
        client = MongoClient(config['db']['connection_string'])
        db = client[config['db']['database_name']]
        collection = db[config['db']['doc_collection']]
    except Exception as e:
        print(f"Ошибка подключения к БД: {e}")
        return

    print("Начинаю обработку документов...")
    count = 0

    cursor = collection.find({}, {"_id": 1, "raw_html": 1})

    for doc in cursor:
        raw_html = doc.get("raw_html")

        if raw_html:
            data = extract_article_data(raw_html)

            if data and data["text"]:
                doc_id = str(doc["_id"])
                filename = os.path.join(OUTPUT_DIR, f"{doc_id}.txt")

                try:
                    with open(filename, "w", encoding="utf-8") as f:
                        f.write(f"{data['title']}\n")
                        f.write(f"{data['description']}\n")
                        f.write(data['text'])
                    count += 1
                except Exception as e:
                    print(f"Ошибка записи {filename}: {e}")

        if count % 100 == 0 and count > 0:
            print(f"Обработано: {count}...")

    print(f"\nГотово! Сохранено {count} файлов в '{OUTPUT_DIR}'.")


if __name__ == "__main__":
    main()

    