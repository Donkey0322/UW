# AI-Assisted Project Report (20 points)


### **Question 1: Exploring the SQL Database and HDFS file size (5 points)**

A. How In Part 1, you were asked to use an AI assistant to find the necessary SQL commands to explore the `CS544` database. Using your own words (that is don't copy/paste AI output), summarize the AI's response. List the commands the AI suggested and what you discovered using them, such as the table names and the relevant columns for the join operation.(2 points)

#### A:
To explore the CS544 MySQL database, Aider suggested first connecting to the server with the MySQL client(`mysql -u root -pabc CS544`) and then using a few commands to examine its structure.
1. `SHOW TABLES;` — to list all tables in the database.
2. `DESCRIBE <table_name>;` — to inspect the columns, data types, and key attributes of each table.
3. A query on `INFORMATION_SCHEMA.KEY_COLUMN_USAGE` — to identify any defined foreign key relationships.

Using`SHOW TABLES;`, I saw that the database includes tables like `loans` and `loan_types`. There weren't any foreign keys clearly defined, but Aider mentioned that I could guess the relationships by looking at column names and data types. So I checked both tables with `DESCRIBE` and noticed that `loans.loan_type_id` matches `loan_types.id`, which probably means they can be joined together.

---
B. List the HDFS command that AI suggested for exploring the file size. (1 point)
#### A:
```bash
hdfs dfs -du -h <path_to_file> (hdfs://boss:9000/hdma-wi-2021.parquet)
```

---
C. Using your own words (that is don't copy/paste AI output), summarize the AI's response for your question on why the file size might be different on HDFS. List any additional prompts (do not copy/paste the output for the prompts) that you had to use to get the AI assistant to talk about compression related details.
#### A:
Aider explained that a file's size on HDFS can look different from the one on a local system because HDFS stores data in fixed-size blocks, so even a small file might take up a whole block. It also keeps several copies of each block on different DataNodes to prevent data loss, which makes the total storage use larger. If the file is stored in compression, the physical size becomes smaller than the original version.

---
### **Question 2: Understanding Performance (5 points)**

In Part 3B, you were instructed to ask an AI to explain why partitioned data queries are faster. Summarize the key points from the AI's response. 


### **Question 3: Analyzing NameNode Logs (10 points)**

In Part 4, after killing a DataNode, you were required to collect the NameNode logs and use an AI to analyze them. Based on your interaction with the AI, answer the following:

A. How does the NameNode detect a DataNode failure? (2 points)


B. What specific log messages indicate that blocks are now under-replicated?(2 points)


C. How long did HDFS take to officially mark the DataNode as dead?(3 points)


D. What recovery mechanisms did HDFS attempt automatically?(3 points)
