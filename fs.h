#pragma once

#include "string_op.h"
#include <limits.h>
#include <sys/stat.h>

typedef struct{
	bool exists;
	size_t size;

} fs_metadata;


fs_metadata get_fs_metadata(string_view filename){
	char buffer[PATH_MAX];
	fs_metadata metadata;
	struct stat st;
	metadata.exists = false;
	if(filename.len + 1 > PATH_MAX){
	return metadata;
	}
// 	memset(buffer,0,sizeof(buffer));
	memcpy(buffer,filename.data, filename.len);
	buffer[filename.len] = 0;
	if(stat(buffer, &st) < 0){
			return metadata;
	}
	metadata.size = st.st_size;
	metadata.exists =  true;
	return metadata;


}
